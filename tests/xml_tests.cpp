/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "df0.hpp"
#include "gtest/gtest.h"
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

using namespace df0;

static std::string element_text(const xml::node_ref<>& node)
{
    std::string result;
    for (auto c : xml::descendants(node))
    {
        if (c.type() == xml::node_type::text || c.type() == xml::node_type::cdata)
            result.append(c.content());
    }
    return result;
}

TEST(XmlTests, IterateChildren)
{
    std::string xml = "<root><item>A</item><item>B</item></root>";
    xml::reader reader(xml);

    std::vector<std::string> contents;
    for (auto node : xml::children(xml::root_element(reader)))
    {
        if (node.name() == "item")
            contents.push_back(element_text(node));
    }

    ASSERT_EQ(contents.size(), 2);
    EXPECT_EQ(contents[0], "A");
    EXPECT_EQ(contents[1], "B");
}

TEST(XmlTests, AttributeConversion)
{
    std::string xml = "<root><item id='42' cost='12.50' valid='true' /></root>";
    xml::reader reader(xml);

    bool found = false;
    for (auto node : xml::children(xml::root_element(reader)))
    {
        if (node.name() == "item")
        {
            found = true;
            auto id = xml::attribute_value<int>(node, "id");
            auto cost = xml::attribute_value<double>(node, "cost");
            
            ASSERT_TRUE(id.has_value());
            EXPECT_EQ(*id, 42);

            ASSERT_TRUE(cost.has_value());
            EXPECT_DOUBLE_EQ(*cost, 12.50);
        }
    }
    EXPECT_TRUE(found);
}

TEST(XmlTests, NestedStructure)
{
    std::string xml = R"(
        <library>
            <section name="Fiction"><book>Book 1</book></section>
            <section name="Non-Fiction"><book>Book 2</book></section>
        </library>
    )";
    xml::reader reader(xml);

    int book_count = 0;
    for (auto section : xml::children(xml::root_element(reader)))
        for (auto book : xml::children(section))
            if (book.name() == "book")
                book_count++;

    EXPECT_EQ(book_count, 2);
}

TEST(XmlTests, Descendants)
{
    std::string xml = "<root><item>A</item><group><item>B</item></group></root>";
    xml::reader reader(xml);

    std::vector<std::string> contents;
    for (auto node : xml::descendants(reader))
    {
        if (node.type() == xml::node_type::element && node.name() == "item")
            contents.push_back(element_text(node));
    }

    ASSERT_EQ(contents.size(), 2);
    EXPECT_EQ(contents[0], "A");
    EXPECT_EQ(contents[1], "B");
}

TEST(XmlTests, IterateAttributes)
{
    std::string xml = "<root><item id='1' color='red' /></root>";
    xml::reader reader(xml);

    bool found = false;
    for (auto node : xml::children(xml::root_element(reader)))
    {
        if (node.name() == "item")
        {
            found = true;
            std::map<std::string, std::string> attrs;
            for (auto attr : xml::attributes(node))
            {
                attrs[std::string(attr.name())] = std::string(attr.value());
            }
            ASSERT_EQ(attrs.size(), 2);
            EXPECT_EQ(attrs["id"], "1");
            EXPECT_EQ(attrs["color"], "red");
        }
    }
    EXPECT_TRUE(found);
}

TEST(XmlTests, Namespaces)
{
    std::string xml = "<root xmlns:h='http://www.w3.org/TR/html4/'><h:table><h:tr><h:td>Apples</h:td></h:tr></h:table></root>";
    xml::reader reader(xml);

    bool found_td = false;
    for (auto node : xml::descendants(xml::root_element(reader)))
    {
        if (node.type() == xml::node_type::element && node.name() == "td")
        {
            found_td = true;
            EXPECT_EQ(element_text(node), "Apples");
            EXPECT_EQ(std::string(node.full_name()), "h:td");
        }
    }
    EXPECT_TRUE(found_td);
}

TEST(XmlTests, ConvertNode)
{
    std::string xml = "<root><item>123.45</item></root>";
    xml::reader reader(xml);
    auto root = xml::root_element(reader);
    auto item = *xml::children(root).begin();
    EXPECT_DOUBLE_EQ(convert::to<double>(element_text(item)), 123.45);
}

TEST(XmlTests, BlanksOption)
{
    std::string xml = "<root> <item>A</item> </root>";
    
    // Default behavior: keep blanks
    {
        xml::reader reader(xml);
        int count = 0;
        // <root> children: text(" "), item, text(" ")
        for (auto node : xml::children(xml::root_element(reader))) count++;
        EXPECT_EQ(count, 3);
    }

    // Ignore blanks
    {
        xml::reader reader(xml, xml::reader_blanks::ignore);
        int count = 0;
        // <root> children: item
        for (auto node : xml::children(xml::root_element(reader))) count++;
        EXPECT_EQ(count, 1);
    }
}

TEST(XmlTests, IgnoreBlanksPreservesSoleWhitespaceTextInInlineElement)
{
    std::string xml = "<root>Sample<span> </span>comment</root>";
    xml::reader reader(xml, xml::reader_blanks::ignore);

    EXPECT_EQ(element_text(xml::root_element(reader)), "Sample comment");
}

TEST(XmlTests, IgnoreBlanksStillSkipsIndentationWhitespace)
{
    std::string xml = "<root>\n\t<span>A</span>\n</root>";
    xml::reader reader(xml, xml::reader_blanks::ignore);

    EXPECT_EQ(element_text(xml::root_element(reader)), "A");
}

TEST(XmlTests, NodeDepth)
{
    std::string xml = "<root><level1><level2/></level1></root>";
    xml::reader reader(xml);
    auto root = xml::root_element(reader);
    EXPECT_EQ(root.depth(), 0);
    
    for(auto l1 : xml::children(root)) {
        EXPECT_EQ(l1.depth(), 1);
        for(auto l2 : xml::children(l1)) {
            EXPECT_EQ(l2.depth(), 2);
        }
    }
}

TEST(XmlTests, ConvertAttributeRef)
{
    std::string xml = "<item id='123' />";
    xml::reader reader(xml);
    auto root = xml::root_element(reader);
    bool found = false;
    for (auto attr : xml::attributes(root)) {
        if (attr.name() == "id") {
            EXPECT_EQ(convert::to<int>(attr), 123);
            found = true;
        }
    }
    EXPECT_TRUE(found);
}

TEST(XmlTests, AttributeValueEntityDecoding)
{
    // Named and numeric character references in attribute values must be
    // decoded by attribute_ref::value() into the normalized form.
    std::string xml = "<r a='A&amp;B' n='&#49;' h='&#x41;' />";
    xml::reader reader(xml);
    auto root = xml::root_element(reader);
    std::string a, n, h;
    for (auto attr : xml::attributes(root)) {
        if (attr.name() == "a") a = std::string{attr.value()};
        if (attr.name() == "n") n = std::string{attr.value()};
        if (attr.name() == "h") h = std::string{attr.value()};
    }
    EXPECT_EQ(a, "A&B");
    EXPECT_EQ(n, "1");
    EXPECT_EQ(h, "A");
}

TEST(XmlTests, CDataHandling)
{
    std::string xml = "<root><![CDATA[<escaped>]]></root>";
    xml::reader reader(xml);
    auto root = xml::root_element(reader);
    EXPECT_EQ(element_text(root), "<escaped>");
}

TEST(XmlTests, RootElementMissing)
{
    std::string xml = "no root";
    xml::reader reader(xml);

    EXPECT_THROW(xml::root_element(reader), df0::errors::base);
}

TEST(XmlTests, PrefixedAttributeLocalName)
{
    std::string xml = R"(
        <root xmlns:r="urn:test">
            <item r:id="42" xlink:href="http://example.com"/>
        </root>
    )";

    xml::reader reader(xml);
    for (auto node : xml::children(xml::root_element(reader)))
    {
        if (node.name() == "item")
        {
            EXPECT_EQ(*xml::attribute_value<int>(node, "id"), 42);

            auto href_attr = xml::find_attribute(node, "href");
            ASSERT_TRUE(href_attr.has_value());
            EXPECT_EQ(href_attr->value(), "http://example.com");

            bool found_full_r_id = false;
            for (auto attr : xml::attributes(node))
            {
                if (attr.full_name() == "r:id")
                    found_full_r_id = true;
                if (attr.name() == "id")
                    EXPECT_EQ(attr.full_name(), "r:id");
            }
            EXPECT_TRUE(found_full_r_id);
        }
    }
}

class event_collector
{
public:
    using event_t = std::variant<
        xml::begin_element,
        xml::end_element,
        xml::text,
        xml::cdata,
        xml::comment,
        xml::processing_instruction,
        xml::xml_declaration,
        xml::doctype>;

    void operator()(const xml::begin_element& e) { events.push_back(e); }
    void operator()(const xml::end_element& e)   { events.push_back(e); }
    void operator()(const xml::text& e)          { events.push_back(e); }
    void operator()(const xml::cdata& e)         { events.push_back(e); }
    void operator()(const xml::comment& e)       { events.push_back(e); }
    void operator()(const xml::processing_instruction& e) { events.push_back(e); }
    void operator()(const xml::xml_declaration& e)        { events.push_back(e); }
    void operator()(const xml::doctype& e)                { events.push_back(e); }

    std::vector<event_t> events;
};

TEST(XmlCursorTests, EmitsBeginTextEnd)
{
    std::string xml = "<root>hello</root>";
    xml::cursor cursor{xml};

    event_collector collector;
    EXPECT_EQ(cursor.next(collector), df0::stream::step_result::progress);
    EXPECT_EQ(cursor.next(collector), df0::stream::step_result::progress);
    EXPECT_EQ(cursor.next(collector), df0::stream::step_result::progress);

    ASSERT_EQ(collector.events.size(), 3);
    EXPECT_TRUE(std::holds_alternative<xml::begin_element>(collector.events[0]));
    EXPECT_TRUE(std::holds_alternative<xml::text>(collector.events[1]));
    EXPECT_TRUE(std::holds_alternative<xml::end_element>(collector.events[2]));
    EXPECT_EQ(std::get<xml::text>(collector.events[1]).content, "hello");

    EXPECT_EQ(cursor.next(collector), df0::stream::step_result::done);
}

TEST(XmlCursorTests, StrictRejectsUnclosedRoot)
{
    std::string xml = "<root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep,
                       xml::reader_policy::strict};

    event_collector collector;
    EXPECT_EQ(cursor.next(collector), df0::stream::step_result::progress); // begin root

    EXPECT_EQ(cursor.next(collector), df0::stream::step_result::error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsMismatchedClosingTag)
{
    std::string xml = "<root><a></b></root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep,
                       xml::reader_policy::strict};

    event_collector collector;

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next(collector);
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsExcessDepth)
{
    // The exact depth limit is an implementation detail; build well past
    // it and confirm strict mode rejects the input rather than recursing
    // without bound.
    std::string xml;
    for (int i = 0; i < 200; ++i)
        xml += "<a>";
    for (int i = 0; i < 200; ++i)
        xml += "</a>";

    xml::cursor cursor{xml, xml::reader_blanks::keep,
                       xml::reader_policy::strict};

    event_collector collector;

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next(collector);
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, LenientClosesUnclosedElementsAtEof)
{
    std::string xml = "<root><item>value</item><item>value2</item>";
    xml::cursor cursor{xml, xml::reader_blanks::keep,
                       xml::reader_policy::lenient};

    event_collector collector;
    std::size_t end_count = 0;

    while (true)
    {
        auto rc = cursor.next(collector);
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    for (const auto& e : collector.events)
    {
        if (std::holds_alternative<xml::end_element>(e))
            ++end_count;
    }

    EXPECT_EQ(end_count, 3); // item, item, root
}

TEST(XmlCursorTests, LenientSkipsMismatchedClosingTag)
{
    std::string xml = "<root><a></b></root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep,
                       xml::reader_policy::lenient};

    event_collector collector;
    bool saw_done = false;

    while (true)
    {
        auto rc = cursor.next(collector);
        if (rc == df0::stream::step_result::done)
        {
            saw_done = true;
            break;
        }
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_done);
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}

TEST(XmlCursorTests, EmitsCommentAndProcessingInstruction)
{
    std::string xml = "<?xml version='1.0'?><!--header--><root><?go fast?></root>";

    xml::cursor cursor{xml};
    event_collector collector;

    while (true)
    {
        auto rc = cursor.next(collector);
        if (rc == df0::stream::step_result::done)
            break;
        EXPECT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(std::any_of(collector.events.begin(), collector.events.end(),
        [](const auto& e) { return std::holds_alternative<xml::comment>(e); }));
    EXPECT_TRUE(std::any_of(collector.events.begin(), collector.events.end(),
        [](const auto& e) { return std::holds_alternative<xml::xml_declaration>(e); }));
    EXPECT_TRUE(std::any_of(collector.events.begin(), collector.events.end(),
        [](const auto& e) { return std::holds_alternative<xml::processing_instruction>(e); }));
}

TEST(XmlTests, DirectElementConversion)
{
    // Verifies the convert_impl overload on node_ref that materializes
    // descendant text and converts it directly to a target value.
    std::string xml = "<root><item>123.45</item></root>";
    xml::reader reader(xml);
    auto root = xml::root_element(reader);
    auto item = *xml::children(root).begin();
    EXPECT_DOUBLE_EQ(convert::to<double>(item), 123.45);
}

TEST(XmlCursorTests, NumericCharacterReferences)
{
    // Decimal and hex numeric character references must be decoded
    // into UTF-8 by the cursor's text emitter.
    std::string xml = "<root>&#65;&#x1F600;</root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep};

    std::string collected_text;
    while (true)
    {
        auto rc = cursor.next([&](auto&& event) {
            using T = std::decay_t<decltype(event)>;
            if constexpr (std::is_same_v<T, xml::text>)
                collected_text.append(event.content);
        });
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    // "&#65;" is 'A' and "&#x1F600;" is U+1F600 encoded as 4 UTF-8 bytes.
    EXPECT_EQ(collected_text, "A\xF0\x9F\x98\x80");
}

TEST(XmlCursorTests, Utf8Names)
{
    // Non-ASCII element and attribute names (allowed by is_xml_name_start
    // and is_attr_name_char via the >= 0x80 byte branch).
    std::string xml = "<caf\xC3\xA9 t\xC3\xA9st=\"v\">body</caf\xC3\xA9>";
    xml::cursor cursor{xml, xml::reader_blanks::keep};

    std::string element_name;
    std::string element_full_name;
    std::string collected_text;

    while (true)
    {
        auto rc = cursor.next([&](auto&& event) {
            using T = std::decay_t<decltype(event)>;
            if constexpr (std::is_same_v<T, xml::begin_element>)
            {
                element_name = std::string{event.name};
                element_full_name = std::string{event.full_name};
            }
            else if constexpr (std::is_same_v<T, xml::text>)
            {
                collected_text.append(event.content);
            }
        });
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_EQ(element_name, "caf\xC3\xA9");
    EXPECT_EQ(element_full_name, "caf\xC3\xA9");
    EXPECT_EQ(collected_text, "body");
}

TEST(XmlCursorTests, StrictRejectsMalformedAttributeSyntax)
{
    // Missing quotes around attribute value must fail strict validation.
    std::string xml = "<root a=1/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsTrailingTextAfterRoot)
{
    std::string xml = "<a/>tail";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    int progress_count = 0;
    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
        ++progress_count;
    }

    EXPECT_TRUE(saw_error);
    EXPECT_EQ(progress_count, 2); // begin <a>, end <a>
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsMultipleTopLevelElements)
{
    std::string xml = "<a/><b/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    int progress_count = 0;
    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
        ++progress_count;
    }

    EXPECT_TRUE(saw_error);
    EXPECT_EQ(progress_count, 2); // begin <a>, end <a>
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, LenientIgnoresTrailingTextAfterRoot)
{
    std::string xml = "<a/>tail";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::lenient};

    bool saw_done = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::done)
        {
            saw_done = true;
            break;
        }
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_done);
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}

TEST(XmlTests, AttributeValueOwnsDecodedString)
{
    // x="A&amp;B" is decoded into the attribute_ref inline buffer. Copy the
    // decoded view into an owning string before the attribute_ref goes out
    // of scope.
    std::string xml = "<root><item x='A&amp;B'><child>text</child></item></root>";
    xml::reader reader(xml);

    std::string value;
    for (auto node : xml::children(xml::root_element(reader)))
    {
        if (node.name() == "item")
        {
            auto x_attr = xml::find_attribute(node, "x");
            value = x_attr ? std::string{x_attr->value()} : "";
        }
    }

    EXPECT_EQ(value, "A&B");
}

TEST(XmlTests, AttributeValueOwnsDecodedNumericReference)
{
    std::string xml = "<root><item x='&#65;' /></root>";
    xml::reader reader(xml);

    std::string value;
    for (auto node : xml::children(xml::root_element(reader)))
    {
        if (node.name() == "item")
        {
            auto x_attr = xml::find_attribute(node, "x");
            value = x_attr ? std::string{x_attr->value()} : "";
        }
    }

    EXPECT_EQ(value, "A");
}

TEST(XmlCursorTests, StrictRejectsAttributeWithoutSeparator)
{
    std::string xml = "<root a=\"1\"b=\"2\"/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsDuplicateAttributes)
{
    std::string xml = "<root a=\"1\" a=\"2\"/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsLiteralLessThanInAttributeValue)
{
    std::string xml = "<root a=\"1<2\"/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsClosingTagWithTrailingJunk)
{
    std::string xml = "<root></root junk>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsUnknownEntityReference)
{
    std::string xml = "<root>&broken;</root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, LenientPreservesUnknownEntityReference)
{
    std::string xml = "<root>&broken;</root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::lenient};

    std::string collected;
    while (true)
    {
        auto rc = cursor.next([&](auto&& event) {
            using T = std::decay_t<decltype(event)>;
            if constexpr (std::is_same_v<T, xml::text>)
                collected.append(event.content);
        });
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_EQ(collected, "&broken;");
}

TEST(XmlCursorTests, StrictRejectsDocumentWithoutRootElement)
{
    std::string xml = "   ";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, AcceptsUtf8Bom)
{
    std::string xml = "\xEF\xBB\xBF" "<?xml version='1.0'?><root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_done = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::done)
        {
            saw_done = true;
            break;
        }
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_done);
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}

TEST(XmlCursorTests, RejectsUtf16Input)
{
    std::string xml = "\xFF\xFE" "<root/>";
    EXPECT_THROW((xml::cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict}),
                 df0::errors::base);
}

TEST(XmlCursorTests, NormalizesLineEndingsInText)
{
    std::string xml = "<root>a\r\nb\rc</root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep};

    std::string collected;
    while (true)
    {
        auto rc = cursor.next([&](auto&& event) {
            using T = std::decay_t<decltype(event)>;
            if constexpr (std::is_same_v<T, xml::text>)
                collected.append(event.content);
        });
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_EQ(collected, "a\nb\nc");
}

TEST(XmlCursorTests, DoctypeSystemIdWithGtInQuotes)
{
    std::string xml = "<!DOCTYPE root SYSTEM \"a>b\"><root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_done = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::done)
        {
            saw_done = true;
            break;
        }
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_done);
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}

TEST(XmlCursorTests, StrictAcceptsDoctypeWithInternalSubset)
{
    // A DOCTYPE with an internal subset is valid XML. The cursor parses
    // it structurally, emits `xml::doctype`, and ignores the DTD contents
    // instead of rejecting the document.
    std::string xml =
        "<!DOCTYPE root [ <!ELEMENT root (#PCDATA)> ]><root>text</root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    event_collector collector;
    while (true)
    {
        auto rc = cursor.next(collector);
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(std::any_of(collector.events.begin(), collector.events.end(),
        [](const auto& e) { return std::holds_alternative<xml::doctype>(e); }));
    EXPECT_TRUE(std::any_of(collector.events.begin(), collector.events.end(),
        [](const auto& e) { return std::holds_alternative<xml::begin_element>(e); }));
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}

TEST(XmlCursorTests, DoctypeEntityDeclarationIsNotExpanded)
{
    // Custom entities from the internal subset are never resolved: the
    // cursor decodes only the five predefined entities and numeric
    // character references, so the unknown reference stays malformed in
    // strict mode.
    std::string xml =
        "<!DOCTYPE root [ <!ENTITY custom \"expanded\"> ]><root>&custom;</root>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsMalformedDoctype)
{
    // Missing the closing '>' of a DOCTYPE must fail strict validation.
    std::string xml = "<!DOCTYPE root <root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, StrictRejectsUnknownDeclaration)
{
    // Any `<!...>` declaration other than comment, CDATA, or DOCTYPE is
    // not valid XML outside a DTD.
    std::string xml = "<!BOGUS foo><root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, LenientSkipsUnknownDeclaration)
{
    std::string xml = "<!BOGUS foo><root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::lenient};

    bool saw_done = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::done)
        {
            saw_done = true;
            break;
        }
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_done);
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}

TEST(XmlCursorTests, StrictRejectsCdataOutsideDocumentElement)
{
    std::string xml = "<![CDATA[top]]><root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::strict};

    bool saw_error = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::error)
        {
            saw_error = true;
            break;
        }
        if (rc == df0::stream::step_result::done)
            break;
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_error);
    EXPECT_TRUE(cursor.parse_exception() != nullptr);
}

TEST(XmlCursorTests, LenientIgnoresCdataOutsideDocumentElement)
{
    std::string xml = "<![CDATA[top]]><root/>";
    xml::cursor cursor{xml, xml::reader_blanks::keep, xml::reader_policy::lenient};

    bool saw_done = false;
    while (true)
    {
        auto rc = cursor.next([](auto&&) {});
        if (rc == df0::stream::step_result::done)
        {
            saw_done = true;
            break;
        }
        ASSERT_EQ(rc, df0::stream::step_result::progress);
    }

    EXPECT_TRUE(saw_done);
    EXPECT_TRUE(cursor.parse_exception() == nullptr);
}
