/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "ocr_parser.h"

#include "document_elements.h"
#include "error_tags.h"
#include <leptonica/allheaders.h>
#include <stack>
#include <tesseract/baseapi.h>
#include <tesseract/ocrclass.h>

#include <boost/algorithm/string/trim.hpp>
#include <boost/lexical_cast.hpp>

#include <filesystem>
#include <cstdlib>
#include <magic_enum/magic_enum_iostream.hpp>
#include "audit/auditor_ref.hpp"
#include "audit/entry.hpp"
#include "audit/json_stream_auditor.hpp"
#include "audit/scope.hpp"
#include "audit/with_auditor.hpp"
#include "named.h"
#include "lru_memory_cache.h"
#include <mutex>
#include "nested_exception.h"
#include <algorithm>
#include <numeric>
#include "resource_path.h"
#include "serialization_data_source.h" // IWYU pragma: keep
#include "serialization_enum.h" // IWYU pragma: keep
#include "serialization_message.h" // IWYU pragma: keep
#include "scoped_stack_push.h"
#include <tesseract/resultiterator.h>
#include "throw_if.h"

namespace df0
{

namespace
{

class leptonica_stderr_capturer
{
public:
    leptonica_stderr_capturer()
    {
        m_contents.clear();
        leptSetStderrHandler(stderr_handler);
    }

    ~leptonica_stderr_capturer()
    {
        leptSetStderrHandler(nullptr);
    }

    std::string contents()
    {
        return boost::algorithm::trim_right_copy(m_contents);
    }

private:
    static void stderr_handler(const char* msg)
    {
        m_contents += msg;
    }

    static thread_local std::string m_contents;
};

thread_local std::string leptonica_stderr_capturer::m_contents;

struct context
{
    const message_callbacks& emit_message;
    bool cancel_requested{ false };
};

} // anonymous namespace

template<typename auditor_type>
struct pimpl_impl<ocr_parser<auditor_type>>
    : with_pimpl_owner<ocr_parser<auditor_type>>,
      private audit::with_auditor<auditor_type>
{
    using owner_type = ocr_parser<auditor_type>;
    using with_pimpl_owner<owner_type>::owner;
    using audit::with_auditor<auditor_type>::auditor;

    explicit pimpl_impl(
        owner_type& owner,
        audit::auditor_ref<auditor_type> auditor_arg)
        : with_pimpl_owner<owner_type>{owner},
          audit::with_auditor<auditor_type>{auditor_arg}
    {}
    std::vector<language> m_languages;
    ocr_confidence_threshold m_ocr_confidence_threshold;
    ocr_timeout m_ocr_timeout;
    ocr_data_path m_ocr_data_path;
    std::stack<context> m_context_stack;

    template <typename T>
	continuation emit_message(T&& object) const
	{
		return m_context_stack.top().emit_message(std::forward<T>(object));
	}

    static bool cancel (void* data, int words)
    {
        (void)words;
        auto context_ptr = reinterpret_cast<context*>(data);
        if (context_ptr->emit_message(ocr::please_wait{}) == continuation::stop)
        {
            context_ptr->cancel_requested = true;
            return true;
        }
        return false;
    }
};  

template<typename auditor_type>
Pix* pixToGrayscale(Pix* pix, audit::auditor_ref<auditor_type> auditor)
{
    audit::scope audit_scope{auditor, audit::no_context};
    Pix* output{};
    const l_int32 depth = pixGetDepth(pix);
    switch(depth)
    {
    case 1:
        // Monochrome (1-bit) inputs are valid PNG/TIFF payloads.
        // Tesseract can consume them, but the rest of the pipeline expects
        // 8-bit grayscale, so expand here.
        // Convert 1 bpp to 8 bpp. Leptonica 1 bpp uses 0 for black and
        // 1 for white. The args (255, 0) map 0 -> 255 (white) and
        // 1 -> 0 (black), producing a standard dark-on-light grayscale
        // image for the rest of the pipeline.
        output = pixConvert1To8(nullptr, pix, 255, 0);
        break;
    case 8:
        output = pixRemoveColormap(pix, REMOVE_CMAP_TO_GRAYSCALE); 
        break;
    case 16:
        {
            auto tmp = pixConvert16To8(pix, 0);
            throw_if(!tmp, "Failed to convert 16-bit image", errors::uninterpretable_data{});
            output = pixRemoveColormap(tmp, REMOVE_CMAP_TO_GRAYSCALE); 
            pixDestroy(&tmp);
            break;
        }
    case 32:
        {
            auto tmp = pixRemoveAlpha(pix);
            throw_if(!tmp, "Failed to remove alpha channel", errors::uninterpretable_data{});
            output = pixConvertRGBToGrayFast(tmp);
            pixDestroy(&tmp);
            break;	
        }
    default:
        throw make_error("Format not supported", depth, errors::uninterpretable_data{});
    }
    throw_if(!output, "Failed to convert image to grayscale", errors::uninterpretable_data{});
    return output;
}

/**
 * @brief Upscale low-DPI images before OCR when it is safe to do so.
 *
 * Tesseract's LSTM engine works best around 300 DPI, but aggressive
 * upscaling amplifies interpolation artifacts and can make glyph shapes
 * less recognizable. This policy therefore:
 *   - does nothing when DPI metadata is missing (no scaling is possible),
 *   - does nothing for already-large JPEGs (upscaling lossy artifacts hurts),
 *   - does nothing for images whose lower DPI is already >= 200,
 *   - otherwise scales by up to 2.0x toward 300 DPI. A 75 DPI image becomes
 *     150 DPI, not 300; preserving glyph shape is more important than
 *     reaching the nominal target exactly.
 *
 * @return A newly allocated Pix owned by the caller, or nullptr when no
 *         scaling was applied.
 */
template<typename auditor_type>
Pix* scale_low_dpi_image(
    Pix* pix,
    audit::auditor_ref<auditor_type> auditor,
    bool source_is_jpeg)
{
    audit::scope audit_scope{auditor, audit::no_context};

    if (!pix)
    {
        return nullptr;
    }

    const l_int32 xres = pixGetXRes(pix);
    const l_int32 yres = pixGetYRes(pix);

    // Missing DPI metadata is common and not an error.
    // No scaling can be performed; the caller keeps the original image.
    if (xres <= 0 || yres <= 0)
    {
        return nullptr;
    }

    const l_int32 width = pixGetWidth(pix);
    const l_int32 height = pixGetHeight(pix);

    constexpr l_int32 jpeg_max_side_length_for_scaling{ 999 };

    // Large low-DPI PNGs are still scaled because lossless sources
    // benefit from upscaling. Large low-DPI JPEGs are skipped because
    // upscaling amplifies compression artifacts and in practice drops
    // valid glyphs such as the digits in "75".
    if (source_is_jpeg &&
        (width >= jpeg_max_side_length_for_scaling ||
         height >= jpeg_max_side_length_for_scaling))
    {
        return nullptr;
    }

    constexpr float min_dpi_to_scale{ 200.f };
    constexpr float target_dpi{ 300.f };
    constexpr float max_scale_factor{ 2.0f };

    // Use the lower DPI dimension to preserve aspect ratio.
    const float lower_dpi = static_cast<float>(
        std::min(xres, yres));

    if (lower_dpi >= min_dpi_to_scale)
    {
        return nullptr;
    }

    const float scale = std::clamp(
        target_dpi / lower_dpi,
        1.0f,
        max_scale_factor);

    Pix* scaled = pixScaleGrayLI(pix, scale, scale);

    throw_if(
        !scaled,
        "Failed to scale image",
        errors::uninterpretable_data{});

    const l_int32 new_xres = static_cast<l_int32>(
        static_cast<float>(xres) * scale);
    const l_int32 new_yres = static_cast<l_int32>(
        static_cast<float>(yres) * scale);

    // Leptonica scaling does not update xres/yres automatically.
    // Tesseract uses these fields internally.
    pixSetResolution(scaled, new_xres, new_yres);

    return scaled;
}

namespace
{
    using tesseract::TessBaseAPI;
    auto tessAPIDeleter = [](TessBaseAPI* tessAPI)
    {
        tessAPI->End();
        delete tessAPI;
    };
    using tessAPIWrapper = std::unique_ptr<TessBaseAPI, decltype(tessAPIDeleter)>;
}

using magic_enum::ostream_operators::operator<<;

namespace
{
    std::mutex tesseract_libtiff_mutex;

    using pix_unique_ptr = std::unique_ptr<PIX, decltype([](PIX* pix) { pixDestroy(&pix); })>;

template<typename auditor_type>
std::shared_ptr<PIX> load_pix(
    const data_source& data,
    audit::auditor_ref<auditor_type> auditor)
{
    audit::scope audit_scope{auditor, [&]{ return "data"_v = data; }};
    static thread_local lru_memory_cache<unique_identifier, std::shared_ptr<PIX>> pix_cache;
    
    return pix_cache.get_or_create(data.id(),
        [&data](const unique_identifier& key)
        {
            std::lock_guard<std::mutex> lock { tesseract_libtiff_mutex };
            leptonica_stderr_capturer leptonica_stderr_capturer;
            std::optional<std::filesystem::path> path = data.path();
            PIX* pix;
            if (path)
            {
                pix = pixRead(path->string().c_str());
            }
            else
            {
                std::span<const std::byte> pic_data = data.span();
                pix = pixReadMem((const unsigned char*)(pic_data.data()), pic_data.size());
            }
            throw_if(!pix, "Could not load image", errors::uninterpretable_data{}, leptonica_stderr_capturer.contents());
            return std::shared_ptr<PIX>{pix, [](PIX* pix) { pixDestroy(&pix); }};
        });
}

template<typename auditor_type>
ocr_data_path default_tessdata_path(audit::auditor_ref<auditor_type> auditor)
{
    audit::scope audit_scope{auditor, audit::no_context};
    std::filesystem::path def_tessdata_path = resource_path("tessdata-fast").string();
    throw_if (!std::filesystem::exists(def_tessdata_path),
        "Could not find tessdata in default location", def_tessdata_path, errors::program_corrupted{});
    return ocr_data_path{def_tessdata_path};
}

const std::vector<mime_type> supported_mime_types
{
    mime_type{"image/tiff"},
    mime_type{"image/jpeg"},
    mime_type{"image/bmp"},
    mime_type{"image/x-ms-bmp"},
    mime_type{"image/x-bmp"},
    mime_type{"image/png"},
    mime_type{"image/x-portable-anymap"},
    mime_type{"image/webp"}
};

} // anonymous namespace

template<typename auditor_type>
ocr_parser<auditor_type>::ocr_parser(
    const std::vector<language>& languages,
    ocr_confidence_threshold ocr_confidence_threshold_arg,
    ocr_timeout ocr_timeout_arg,
    ocr_data_path ocr_data_path_arg,
    audit::auditor_ref<auditor_type> auditor)
    : with_pimpl<ocr_parser<auditor_type>>(auditor)
{
    audit::scope audit_scope{this->auditor(), [&]{
        return
            "languages"_v = languages,
            "ocr_confidence_threshold_arg"_v = ocr_confidence_threshold_arg,
            "ocr_timeout_arg"_v = ocr_timeout_arg,
            "ocr_data_path_arg"_v = ocr_data_path_arg;
    }};
    impl().m_languages = languages;
    impl().m_ocr_confidence_threshold = ocr_confidence_threshold_arg;
    impl().m_ocr_timeout = ocr_timeout_arg;
    impl().m_ocr_data_path = ocr_data_path_arg.v.empty()
        ? default_tessdata_path(this->auditor())
        : ocr_data_path_arg;
}

template<typename auditor_type>
void ocr_parser<auditor_type>::parse(
    const data_source& data,
    const std::vector<language>& languages)
{
    audit::scope audit_scope{auditor(), [&]{
        return "data"_v = data, "languages"_v = languages;
    }};

    tessAPIWrapper api{ nullptr, tessAPIDeleter };
    api.reset(new TessBaseAPI{});

    std::string langs = std::accumulate(languages.begin(), languages.end(), std::string{},
      [](const std::string& acc, const language& lang)
      {
        return acc + (acc.empty() ? "" : "+") + boost::lexical_cast<std::string>(lang);
      });
    audit::entry(auditor(), [&]{ return "langs"_v = langs; });

    {
        std::lock_guard<std::mutex> tesseract_libtiff_mutex_lock{ tesseract_libtiff_mutex };
        throw_if (api->Init(impl().m_ocr_data_path.v.string().c_str(), langs.c_str()) != 0,
            "Could not initialize tesseract", impl().m_ocr_data_path.v.string(), langs);
    }

    // Read the image and convert to a gray-scale image
    pix_unique_ptr gray{ nullptr };

    std::shared_ptr<PIX> image = load_pix(
        data,
        auditor());

    // JPEG artifacts are amplified by upscaling. Detect the source format
    // from the pipeline's MIME type rather than relying on Leptonica's
    // internal format enum, so the scaling policy can treat lossy JPEG
    // inputs differently from clean sources such as PNG.
    const auto detected_mime = data.highest_confidence_mime_type();
    const bool source_is_jpeg =
        detected_mime && *detected_mime == mime_type{"image/jpeg"};

    pix_unique_ptr inverted{ nullptr };
    gray.reset(pixToGrayscale(
        image.get(),
        auditor()));

    if (Pix* scaled = scale_low_dpi_image(
            gray.get(),
            auditor(),
            source_is_jpeg))
    {
        gray.reset(scaled);
    }

    std::unique_ptr<NUMA, decltype([](NUMA* numa) { numaDestroy(&numa); })> histogram{ pixGetGrayHistogram(gray.get(), 1) };
    throw_if(!histogram, "Failed to compute image histogram", errors::uninterpretable_data{});

    double weight_sum{ 0 };
    double sum{ 0 };

    constexpr int shadeScale{ 256 }; // where 0 - black, 255 - white
    for(int i{ 0 }; i < shadeScale; ++i)
    {
        l_int32 bin_count{ 0 };
        throw_if(
            numaGetIValue(histogram.get(), i, &bin_count) != 0,
            "Failed to read image histogram",
            errors::uninterpretable_data{});

        // calculating weighted average of shade.
        // Promote before multiplying: bin_count can be very large for
        // high-resolution images, and 32-bit signed multiplication
        // (i + 1) * bin_count would overflow.
        const double bin_count_d = static_cast<double>(bin_count);
        sum += static_cast<double>(i + 1) * bin_count_d;
        weight_sum += bin_count_d;
    }

    throw_if(weight_sum == 0, "Image histogram is empty", errors::uninterpretable_data{});

    // Invert only when the average shade is darker than mid-gray.
    // This normalizes dark-background/light-text images before OCR.
    if(static_cast<int>(sum / weight_sum) <= shadeScale / 2)
    {
        inverted.reset(pixInvert(nullptr, gray.get()));
        throw_if(!inverted,
            "Failed to invert image",
            errors::uninterpretable_data{});
    }
    else
    {
        inverted.reset(gray.release());
    }

    api->SetImage(inverted.get());
    tesseract::ETEXT_DESC monitor;
    if (impl().m_ocr_timeout.v)
    {
        monitor.set_deadline_msecs(*impl().m_ocr_timeout.v);
    }
    monitor.cancel = &pimpl_impl<ocr_parser>::cancel;
    monitor.cancel_this = reinterpret_cast<void*>(&impl().m_context_stack.top());

    // Recognize the image.
    // Tesseract has no distinct return code for consumer-requested
    // cancellation: both a hard recognition failure and a cancelled
    // recognition report a non-zero (typically negative) result. We
    // therefore consult the cancel flag we set ourselves to avoid
    // misreporting a graceful cancellation as a recognition error.
    const int recognition_result = api->Recognize(&monitor);

    throw_if(
        recognition_result != 0 &&
        !impl().m_context_stack.top().cancel_requested,
        "Tesseract recognition failed",
        errors::uninterpretable_data{});

    if (impl().m_context_stack.top().cancel_requested)
    {
        return;
    }

    // Iterate through results and emit messages: Block -> Paragraph -> Line -> Word
    const float confidence_threshold = impl().m_ocr_confidence_threshold.v.value_or(75.0f);

    std::unique_ptr<tesseract::ResultIterator> rit(api->GetIterator());
    throw_if(!rit, "Could not obtain OCR result iterator", errors::uninterpretable_data{});

    rit->Begin(); // Start at page level
    do { // Iterate Blocks (RIL_BLOCK)
        // TODO: Add styling attributes from rit->BoundingBox(RIL_BLOCK, ...) if needed
        impl().emit_message(document::section{});

        do { // Iterate Paragraphs (RIL_PARA) within the current Block
            // TODO: Add styling attributes from rit->BoundingBox(RIL_PARA, ...) if needed
            impl().emit_message(document::paragraph{});
            bool current_line_had_high_confidence_text = false; // Used for BreakLine logic

            do { // Iterate TextLines (RIL_TEXTLINE) within the current Paragraph
                current_line_had_high_confidence_text = false; // Reset for each new line
                bool previous_word_on_line_was_high_confidence = false; // For spacing between words

                do { // Iterate Words (RIL_WORD) within the current TextLine
                    const char* word_chars = rit->GetUTF8Text(tesseract::RIL_WORD);
                    std::string current_word_str;
                    if (word_chars)
                    {
                        current_word_str = word_chars;
                        delete[] word_chars; // Tesseract requires freeing this
                        boost::algorithm::trim(current_word_str);
                    }
                    if (!current_word_str.empty()) {
                        float conf = rit->Confidence(tesseract::RIL_WORD);
                        if (conf >= confidence_threshold) {
                            if (previous_word_on_line_was_high_confidence) {
                                impl().emit_message(document::text{" "}); // Add space before the current word
                            }
                            impl().emit_message(document::text{current_word_str});
                            current_line_had_high_confidence_text = true;
                            previous_word_on_line_was_high_confidence = true;
                        }
                        // Do not reset the flag on low-confidence words: it tracks
                        // whether any word has already been emitted on this line,
                        // so a skipped word must not suppress the space before the
                        // next emitted word.
                    }
                    // Empty words also leave the flag untouched: they must not
                    // clear the "already emitted a word" state for the line.

                    // Regardless of word content, if the iterator is at the last word
                    // of the current structural RIL_TEXTLINE, break this word loop.
                    if (rit->IsAtFinalElement(tesseract::RIL_TEXTLINE, tesseract::RIL_WORD)) {
                        break;
                    }
                } while (rit->Next(tesseract::RIL_WORD)); // Attempt to advance to the next word

                // End of TextLine processing
                if (current_line_had_high_confidence_text) {
                    // Add BreakLine if not the last line of the current paragraph
                    if (!rit->IsAtFinalElement(tesseract::RIL_PARA, tesseract::RIL_TEXTLINE)) {
                        // TODO: Add styling attributes from rit->BoundingBox(RIL_TEXTLINE, ...) to BreakLine if needed
                        impl().emit_message(document::break_line{});
                    }
                }
                // Check if this was the last line in the current paragraph before trying to advance to the next line.
                if (rit->IsAtFinalElement(tesseract::RIL_PARA, tesseract::RIL_TEXTLINE)) {
                    break; // Break from RIL_TEXTLINE loop; Next(RIL_PARA) will be called.
                }
            } while (rit->Next(tesseract::RIL_TEXTLINE)); // Advances to next line in this paragraph

            // End of Paragraph processing
            impl().emit_message(document::close_paragraph{});
            // Check if this was the last paragraph in the current block before trying to advance to the next paragraph.
            if (rit->IsAtFinalElement(tesseract::RIL_BLOCK, tesseract::RIL_PARA)) {
                break; // Break from RIL_PARA loop; Next(RIL_BLOCK) will be called.
            }
        } while (rit->Next(tesseract::RIL_PARA)); // Advances to next paragraph in this block

        // End of Block processing
        impl().emit_message(document::close_section{});
    } while (rit->Next(tesseract::RIL_BLOCK)); // Advances to next block on the page
}

template<typename auditor_type>
continuation ocr_parser<auditor_type>::operator()(
    message_ptr msg,
    const message_callbacks& emit_message)
{
    audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

    auto process = [this](const data_source& data, const message_callbacks& emit_message) {
        audit::scope data_audit_scope{this->auditor(), [&]{ return "data"_v = data; }};
        scoped::stack_push<context> context_guard{impl().m_context_stack, context{emit_message}};
        emit_message(document::document{.metadata = []() { return attributes::metadata{}; }});
        parse(data, impl().m_languages.size() > 0 ? impl().m_languages : std::vector({ language::eng }));
        emit_message(document::close_document{});
        return continuation::proceed;
    };

    if (msg->is<data_source>())
    {
        audit::scope data_source_audit_scope{auditor(), audit::no_context};
        const data_source& data = msg->get<data_source>();
        data.assert_not_encrypted();
        if (data.has_highest_confidence_mime_type_in(supported_mime_types))
            return process(msg->get<data_source>(), emit_message);
        else
            return emit_message(std::move(msg));
    }
    else if (msg->is<document::image>())
    {
        audit::scope image_audit_scope{auditor(), audit::no_context};
        document::image& image = msg->get<document::image>();
        image.source.assert_not_encrypted();
        if (!image.source.highest_confidence_mime_type().has_value())
        {
            audit::entry(auditor(), audit::no_context);
            return emit_message(std::move(msg));
        }
        if (!image.source.has_highest_confidence_mime_type_in(supported_mime_types))
        {
            audit::entry(auditor(), audit::no_context);
            return emit_message(std::move(msg));
        }
        image.structured_content_streamer =
            [process, data = image.source](const message_callbacks& emit_message) -> continuation
            {
                try
                {
                    return process(data, emit_message);
                }
                catch (const std::exception&)
                {
                    emit_message(make_nested_ptr(std::current_exception(), make_error("OCR processing of image failed")));
                    return continuation::proceed;
                }
            };
        return emit_message(std::move(msg));
    }
    else
        return emit_message(std::move(msg));
}

template<typename auditor_type>
audit::auditor_ref<auditor_type> ocr_parser<auditor_type>::auditor()
{
    return impl().auditor();
}

template class ocr_parser<df0::audit::null_auditor>;
template class ocr_parser<df0::audit::json_stream_auditor>;

} // namespace df0
