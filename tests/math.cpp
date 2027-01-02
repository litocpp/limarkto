#include <rstd/test/gtest.hpp>
import limarkto;
using namespace rstd::prelude;
using namespace rstd::literals;

static auto parse_math(ref<str> source) -> limarkto::Document {
    limarkto::ParseOptions options;
    options.extensions      = limarkto::Extensions::gfm();
    options.extensions.math = true;
    return limarkto::parse(String::make(source), options).unwrap();
}
static auto count_kind(const limarkto::Document& document, limarkto::NodeKind kind) -> unsigned {
    unsigned count {};
    for (usize i {}; i < document.node_count(); ++i)
        if (document.node(document.handle({ i }))->get().kind == kind) ++count;
    return count;
}
TEST(Math, DefaultIsDisabledAndCodeIsLiteral) {
    auto plain = limarkto::parse(String::make("$x$\n\n$$\ny\n$$"_str)).unwrap();
    EXPECT_EQ(count_kind(plain, limarkto::NodeKind::InlineMath), 0u);
    EXPECT_EQ(count_kind(plain, limarkto::NodeKind::Math), 0u);
    auto code = parse_math("`$x$`\n\n```text\n$$\ny\n$$\n```\n\n\\$x and $20."_str);
    EXPECT_EQ(count_kind(code, limarkto::NodeKind::InlineMath), 0u);
    EXPECT_EQ(count_kind(code, limarkto::NodeKind::Math), 0u);
}
TEST(Math, InlineDelimiterRunsPreserveTexAndOriginalRanges) {
    auto               doc = parse_math("中文 $ x_1 &amp; \\alpha $ and $$a$b$$ then $a\nb$."_str);
    unsigned           found {};
    array<ref<str>, 3> expected { "x_1 &amp; \\alpha"_str, "a$b"_str, "a\nb"_str };
    for (usize i {}; i < doc.node_count(); ++i) {
        auto node = doc.node(doc.handle({ i })).unwrap();
        if (node->kind != limarkto::NodeKind::InlineMath) continue;
        ASSERT_LT(found, 3u);
        EXPECT_EQ(node->literal.as_str(), expected[usize(found++)]);
        EXPECT_TRUE(doc.text(node->span).unwrap()->starts_with("$"_str));
    }
    EXPECT_EQ(found, 3u);
}
TEST(Math, BlockFencesInterruptParagraphsAndRetainClosure) {
    auto doc  = parse_math("Before\n$$ math\n\\frac{1}{2}\n$$$\nAfter\n\n$$\nunfinished"_str);
    auto root = doc.node(doc.root()).unwrap();
    ASSERT_EQ(root->children.len(), usize(4));
    auto math = doc.node(doc.handle(root->children[usize(1)])).unwrap();
    EXPECT_EQ(math->kind, limarkto::NodeKind::Math);
    EXPECT_EQ(math->literal.as_str(), "\\frac{1}{2}"_str);
    EXPECT_EQ(math->info.as_str(), "math"_str);
    EXPECT_TRUE(math->closed);
    EXPECT_FALSE(doc.node(doc.handle(root->children[usize(3)]))->get().closed);
}
TEST(Math, ContainersAndTablesUseTheSameParser) {
    auto doc = parse_math("> $$\n> x\n> $$\n\n- $y$\n\n| formula |\n| --- |\n| $z$ |\n"_str);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::Math), 1u);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::InlineMath), 2u);
}
TEST(Math, UnclosedInlineAndMismatchedRunsRemainText) {
    auto doc = parse_math("Before $unclosed\n\n$one$$\n\n$$x$$"_str);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::InlineMath), 1u);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::Math), 0u);
}
TEST(Math, TexFencesRetainLiteralSpansAndStreamingState) {
    auto doc  = parse_math("Before\n\\[  \n\\alpha = \\frac{1}{2}\n\\]\nAfter\n\n\\[\nx\n$$"_str);
    auto root = doc.node(doc.root()).unwrap();
    ASSERT_EQ(root->children.len(), usize(4));
    auto math = doc.node(doc.handle(root->children[usize(1)])).unwrap();
    EXPECT_EQ(math->kind, limarkto::NodeKind::Math);
    EXPECT_EQ(math->literal.as_str(), "\\alpha = \\frac{1}{2}"_str);
    EXPECT_EQ(doc.text(math->span).unwrap(), "\\[  \n\\alpha = \\frac{1}{2}\n\\]"_str);
    EXPECT_TRUE(math->closed);
    auto pending = doc.node(doc.handle(root->children[usize(3)])).unwrap();
    EXPECT_EQ(pending->kind, limarkto::NodeKind::Math);
    EXPECT_EQ(pending->literal.as_str(), "x\n$$"_str);
    EXPECT_FALSE(pending->closed);
}
TEST(Math, TexPairsPreserveEscapesAndDoNotParseMarkdownInside) {
    auto doc = parse_math("中文 \\(x_1 &amp; [a](b) \\\\) \\beta\\) and \\[a+b\\] end"_str);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::InlineMath), 1u);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::Math), 1u);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::Link), 0u);
    for (usize i {}; i < doc.node_count(); ++i) {
        auto node = doc.node(doc.handle({ i })).unwrap();
        if (node->kind == limarkto::NodeKind::InlineMath) {
            EXPECT_EQ(node->literal.as_str(), "x_1 &amp; [a](b) \\\\) \\beta"_str);
            EXPECT_EQ(doc.text(node->span).unwrap(), "\\(x_1 &amp; [a](b) \\\\) \\beta\\)"_str);
        }
        if (node->kind == limarkto::NodeKind::Math) {
            EXPECT_EQ(node->literal.as_str(), "a+b"_str);
            EXPECT_EQ(doc.text(node->span).unwrap(), "\\[a+b\\]"_str);
        }
    }
}
TEST(Math, TexClosingDelimiterKeepsBothSidesOfTheLine) {
    auto doc  = parse_math("\\[\na \\\\] + b\\]。下文\nmore"_str);
    auto root = doc.node(doc.root()).unwrap();
    ASSERT_EQ(root->children.len(), usize(2));
    auto math = doc.node(doc.handle(root->children[usize(0)])).unwrap();
    EXPECT_EQ(math->literal.as_str(), "a \\\\] + b"_str);
    EXPECT_EQ(doc.text(math->span).unwrap(), "\\[\na \\\\] + b\\]"_str);
    EXPECT_TRUE(math->closed);
    auto next = doc.node(doc.handle(root->children[usize(1)])).unwrap();
    EXPECT_EQ(doc.text(next->span).unwrap(), "。下文\nmore"_str);
}
TEST(Math, TexDelimitersRespectExtensionsCodeAndContainers) {
    auto plain = limarkto::parse(String::make("\\(x\\)\n\\[\ny\n\\]"_str)).unwrap();
    EXPECT_EQ(count_kind(plain, limarkto::NodeKind::InlineMath), 0u);
    EXPECT_EQ(count_kind(plain, limarkto::NodeKind::Math), 0u);
    auto escaped =
        parse_math("`\\(x\\)` \\\\(x\\\\) \\\\[x\\\\] \\(open\\]\n\n~~~\n\\[\ny\n\\]\n~~~"_str);
    EXPECT_EQ(count_kind(escaped, limarkto::NodeKind::InlineMath), 0u);
    EXPECT_EQ(count_kind(escaped, limarkto::NodeKind::Math), 0u);
    auto doc = parse_math("> \\[\n> x\n> \\]\n> next\ncontinued\n\n- \\(y\\)"_str);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::Math), 1u);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::InlineMath), 1u);
    EXPECT_EQ(count_kind(doc, limarkto::NodeKind::SoftBreak), 1u);
}
