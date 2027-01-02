// Tests of the template language, error messages, limits and files

#define BOOST_TEST_MODULE "TemplateFormatterTest"

#include "Exception.h"
#include "StringConversion.h"
#include "TemplateFormatter.h"
#include <boost/test/included/unit_test.hpp>
#include <atomic>
#include <chrono>
#include <clocale>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <limits>
#include <pthread.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{
namespace fs = std::filesystem;
using Fmi::CDT;
using Fmi::TemplateFormatter;
using std::string;

// The template files are written to a new directory, which is removed at the end
struct Directory
{
  const fs::path top = fs::current_path();
  string name = "TemplateFormatterTest-XXXXXX";
  Directory()
  {
    if (!mkdtemp(&name[0]))
      throw std::runtime_error("cannot create a directory");
    fs::current_path(name);
  }
  ~Directory()
  {
    fs::current_path(top);
    fs::remove_all(name);
  }
};

BOOST_GLOBAL_FIXTURE(Directory);

// Replace a file in one step, as an editor or a package manager does. The new
// file has another inode, so the change is seen at once.
void save(const string& file, const string& text)
{
  const string temporary = file + ".new";
  {
    std::ofstream out(temporary, std::ios::binary);
    out << text;
    if (!out.flush())
      throw std::runtime_error("cannot write " + temporary);
  }
  fs::rename(temporary, file);
}

string repeat(const string& text, int count)
{
  string result;
  for (int i = 0; i < count; ++i)
    result += text;
  return result;
}
CDT sample()
{
  CDT data(CDT::HASH_VAL);
  data["n"] = 1;
  data["s"] = "text";
  data["number"] = "12";
  data["a"] = CDT(CDT::ARRAY_VAL);
  for (int i = 0; i < 20; ++i)
  {
    data["a"][i]["name"] = "item " + Fmi::to_string(i);
    data["a"][i]["value"] = Fmi::to_string(i * 0.5);
  }
  return data;
}

// The parameters of the exception that the function throws
struct Problem
{
  string file, line, column, reason, chain, what;
};

Problem problemOf(const std::function<void()>& function)
{
  try
  {
    function();
  }
  catch (const Fmi::Exception& e)
  {
    auto get = [&e](const char* name)
    {
      const char* value = e.getParameterValue(name);
      return string(value ? value : "");
    };
    return {
        get("Template"), get("Line"), get("Column"), get("Reason"), get("Included from"), e.what()};
  }
  return {"", "", "", "no error was thrown", "", ""};
}

string renderText(const string& text,
                  const CDT& data,
                  const TemplateFormatter::Limits& limits = TemplateFormatter::Limits())
{
  save("text.tmpl", text);
  string output;
  TemplateFormatter("text.tmpl").render(data, output, limits);
  return output;
}

void check(const string& name, const string& text, const CDT& input, const string& expected)
{
  BOOST_TEST_CONTEXT(name)
  {
    try
    {
      BOOST_CHECK_EQUAL(renderText(text, input), expected);
    }
    catch (const std::exception& e)
    {
      BOOST_ERROR(e.what());
    }
  }
}

// The message must contain the given text, normally file:line
void fails(const string& name, const string& text, const CDT& input, const string& expected)
{
  BOOST_TEST_CONTEXT(name)
  {
    const auto problem = problemOf([&] { renderText(text, input); });
    BOOST_CHECK_MESSAGE(problem.what.find(expected) != string::npos,
                        "expected '" + expected + "' in '" + problem.what + "'");
  }
}

CDT array(std::initializer_list<CDT> values)
{
  CDT result(CDT::ARRAY_VAL);
  for (const auto& value : values)
    result.PushBack(value);
  return result;
}

CDT hash(std::initializer_list<std::pair<const char*, CDT>> values)
{
  CDT result(CDT::HASH_VAL);
  for (const auto& value : values)
    result[string(value.first)] = value.second;
  return result;
}

BOOST_AUTO_TEST_CASE(loops)
{
  const string fields =
      "<TMPL_foreach a as i>"
      "<TMPL_var i.__first__>|<TMPL_var i.__inner__>|"
      "<TMPL_var i.__last__>|<TMPL_var i.__odd__>|"
      "<TMPL_var i.__even__>|<TMPL_var i.__counter__>|"
      "<TMPL_var i.__index__>|<TMPL_var i.__key__>|"
      "<TMPL_var i.__value__>|<TMPL_var i.__other__>;"
      "</TMPL_foreach>";
  auto a = [](const CDT& value) { return hash({{"a", value}}); };

  check("empty array", fields, a(CDT(CDT::ARRAY_VAL)), "");
  check("empty hash", fields, a(CDT(CDT::HASH_VAL)), "");
  check("one element", fields, a(array({"x"})), "1|||1||1|0||x|;");
  check("two elements", fields, a(array({"x", "y"})), "1|||1||1|0||x|;||1||1|2|1||y|;");
  check("three elements",
        fields,
        a(array({"x", "y", "z"})),
        "1|||1||1|0||x|;|1|||1|2|1||y|;||1|1||3|2||z|;");
  check("one key", fields, a(hash({{"k", "v"}})), "1|||1||1||k|v|;");
  check("three keys",
        fields,
        a(hash({{"m", 2}, {"z", 3}, {"k", 1}})),
        "1|||1||1||k|1|;|1|||1|2||m|2|;||1|1||3||z|3|;");
  check("bytewise key order",
        "<TMPL_foreach a as i><TMPL_var i.__key__>,</TMPL_foreach>",
        a(hash({{"z", 1}, {"B", 1}, {"a", 1}, {"10", 1}, {"9", 1}})),
        "10,9,B,a,z,");
  check("missing loop field is undefined, not zero",
        "<TMPL_foreach a as i><TMPL_var defined(i.__index__)>"
        "<TMPL_var concat(\"-\", (i.__index__ + 1))></TMPL_foreach>",
        a(hash({{"k", 1}, {"m", 1}})),
        "0-10-1");
  check("separator idiom",
        "<TMPL_foreach a as i><TMPL_var i><TMPL_unless i.__last__>,"
        "</TMPL_unless></TMPL_foreach>",
        a(array({1, 2, 3})),
        "1,2,3");

  const string loop = "[<TMPL_foreach a as i>x</TMPL_foreach>]";
  check("foreach over undefined", loop, CDT(CDT::HASH_VAL), "[]");
  check("foreach over integer", loop, a(7), "[]");
  check("foreach over real", loop, a(7.5), "[]");
  check("foreach over empty string", loop, a(""), "[]");

  const CDT rows = hash({{"rows", array({array({1, 2}), array({3}), array({4, 5, 6})})}});
  check("break",
        "<TMPL_foreach rows as r><TMPL_if (r.__counter__ == 2)>"
        "<TMPL_break></TMPL_if><TMPL_var r.__index__>;"
        "</TMPL_foreach>end",
        rows,
        "0;end");
  check("break ends only the innermost loop",
        "<TMPL_foreach rows as r><TMPL_foreach r as c><TMPL_var c>"
        "<TMPL_unless c.__last__><TMPL_break></TMPL_unless></TMPL_foreach>;"
        "</TMPL_foreach>",
        rows,
        "1;3;4;");
  check("outer loop fields in an inner loop",
        "<TMPL_foreach rows as r><TMPL_foreach r as c>"
        "<TMPL_var r.__counter__>.<TMPL_var c.__counter__>=<TMPL_var c> "
        "</TMPL_foreach></TMPL_foreach>",
        rows,
        "1.1=1 1.2=2 2.1=3 3.1=4 3.2=5 3.3=6 ");
  check("reused alias shadows and returns",
        "<TMPL_foreach rows as r><TMPL_foreach r as r><TMPL_var r>,"
        "</TMPL_foreach><TMPL_var size(r)>;</TMPL_foreach>",
        rows,
        "1,2,2;3,1;4,5,6,3;");
  check("alias with the name of the array",
        "<TMPL_foreach rows as rows><TMPL_var size(rows)></TMPL_foreach>"
        "/<TMPL_var size(rows)>",
        rows,
        "213/3");
}

BOOST_AUTO_TEST_CASE(names)
{
  const CDT nested =
      hash({{"m", "rootm"},
            {"a", array({hash({{"m", "outer"}, {"n", "ON"}, {"b", array({hash({{"q", 1}})})}})})}});
  check("bare names skip items of outer loops",
        "<TMPL_foreach a as i><TMPL_foreach i.b as k>(<TMPL_var m>|"
        "<TMPL_var i.m>|<TMPL_var n>|<TMPL_var q>)</TMPL_foreach>"
        "</TMPL_foreach>",
        nested,
        "(rootm|outer||1)");
  const CDT items = hash({{"n", "root"},
                          {"a",
                           array({hash({{"n", "item"}}),
                                  CDT(CDT::HASH_VAL),
                                  hash({{"n", CDT()}}),
                                  hash({{"n", ""}})})}});
  check("bare name falls back to root",
        "<TMPL_foreach a as i>(<TMPL_var n>,<TMPL_var i.n>)</TMPL_foreach>",
        items,
        "(item,item)(root,)(root,)(,)");
  check("bare name with scalar items",
        "<TMPL_foreach a as i><TMPL_var n></TMPL_foreach>",
        hash({{"n", "r"}, {"a", array({1, "x"})}}),
        "rr");
  check("nested foreach over a bare field",
        "<TMPL_foreach a as i><TMPL_foreach b as k><TMPL_var k.q>"
        "</TMPL_foreach></TMPL_foreach>",
        nested,
        "1");
  check("alias is not visible after the loop",
        "<TMPL_foreach a as i></TMPL_foreach>[<TMPL_var i>]",
        items,
        "[]");

  const CDT odd = hash(
      {{"__counter__", "root"}, {"a", array({hash({{"__first__", "item"}, {"__foo__", "foo"}})})}});
  check("loop fields and item keys of the same spelling",
        "<TMPL_foreach a as i><TMPL_var i.__first__>|"
        "<TMPL_var i[\"__first__\"]>|<TMPL_var i.__value__.__first__>|"
        "<TMPL_var i.__foo__>|<TMPL_var __foo__>|<TMPL_var __counter__>"
        "</TMPL_foreach>",
        odd,
        "1|item|item||foo|root");

  const string missing =
      "[<TMPL_var x>][<TMPL_var x.y.z>][<TMPL_var x[3].y>]"
      "<TMPL_if x>T<TMPL_else>F</TMPL_if>"
      "<TMPL_unless x.y>T<TMPL_else>F</TMPL_unless>"
      "<TMPL_var defined(x)><TMPL_var size(x)>";
  check("missing names", missing, CDT(CDT::HASH_VAL), "[][][]FT00");
  check("undefined root", missing, CDT(), "[][][]FT00");
}

BOOST_AUTO_TEST_CASE(indexes)
{
  const CDT data = hash({{"a", array({10, 20, 30})},
                         {"h", hash({{"0", "zero"}, {"k", "v"}})},
                         {"i", 1},
                         {"s", "2"},
                         {"r", 1.9},
                         {"key", "k"}});
  check("array index", "<TMPL_var a[0]>,<TMPL_var a[i]>,<TMPL_var a[(i+1)]>", data, "10,20,30");
  check("real index truncates", "<TMPL_var a[r]>", data, "20");
  check("index out of range", "[<TMPL_var a[3]>][<TMPL_var a[99].x>]", data, "[][]");
  check("negative index", "[<TMPL_var a[-1]>]", data, "[]");
  check("undefined index", "[<TMPL_var a[nope]>][<TMPL_var i[nope]>]", data, "[][]");
  check("hash index",
        "<TMPL_var h[\"k\"]>,<TMPL_var h[key]>,<TMPL_var h[0]>,"
        "[<TMPL_var h[1]>]",
        data,
        "v,v,zero,[]");
  check("index from an outer loop",
        "<TMPL_foreach a as x><TMPL_foreach h as y>"
        "<TMPL_var a[x.__index__]>,</TMPL_foreach></TMPL_foreach>",
        data,
        "10,10,20,20,30,30,");
  check("huge index", "[<TMPL_var x[4294967296]>]", hash({{"x", array({7})}}), "[]");
}

BOOST_AUTO_TEST_CASE(values)
{
  const CDT data = hash({{"n", 5},
                         {"neg", -3},
                         {"r", 1.5},
                         {"one", 1.0},
                         {"tiny", 0.00001},
                         {"third", 1.0 / 3},
                         {"big", CDT(9007199254740993)},
                         {"s", "1.50"},
                         {"ten", "10"},
                         {"nine", "9"},
                         {"x", "x"},
                         {"y", "y"},
                         {"a", array({1, 2})},
                         {"nan", std::numeric_limits<double>::quiet_NaN()}});
  check("number text",
        "<TMPL_var n>,<TMPL_var neg>,<TMPL_var r>,<TMPL_var one>,"
        "<TMPL_var tiny>,<TMPL_var third>,<TMPL_var big>",
        data,
        "5,-3,1.5,1,1e-05,0.3333333333333333,9007199254740993");
  check("numeric string keeps its text",
        "<TMPL_var (s+0)>,<TMPL_var (s == 1)>,<TMPL_var s>",
        data,
        "1.5,0,1.50");
  check("arithmetic",
        "<TMPL_var (n+neg)>,<TMPL_var (n-r)>,<TMPL_var (n*r)>,"
        "<TMPL_var (1+2*3)>,<TMPL_var ((1+2)*3)>,<TMPL_var (9-3-2)>,"
        "<TMPL_var (ten*nine)>,<TMPL_var (x+1)>,<TMPL_var (nope+1)>,"
        "<TMPL_var (a+1)>,<TMPL_var (big+0)>,<TMPL_var (r+r)>",
        data,
        "2,3.5,7.5,7,9,4,90,1,1,3,9007199254740993,3");
  check("negation",
        "<TMPL_var -n>,<TMPL_var -neg>,<TMPL_var -r>,<TMPL_var -nope>,"
        "<TMPL_var -ten>,<TMPL_var (3 - -n)>",
        data,
        "-5,3,-1.5,0,10,8");
  check("numeric string comparison",
        "<TMPL_var (ten > nine)><TMPL_var (ten < nine)>"
        "<TMPL_var (ten == \"10.0\")><TMPL_var (ten != 10)>"
        "<TMPL_var (ten >= 10)><TMPL_var (ten <= 9)>",
        data,
        "101010");
  check("other strings compare as zero",
        "<TMPL_var (x == y)><TMPL_var (x == 0)><TMPL_var (x != \"z\")>"
        "<TMPL_var (nope == 0)><TMPL_var (a == 0)><TMPL_var (a > 1)>",
        data,
        "110110");
  check("comparison operators",
        "<TMPL_var (n > 5)><TMPL_var (n >= 5)><TMPL_var (n < 5)>"
        "<TMPL_var (n <= 5)><TMPL_var (n == 5)><TMPL_var (n != 5)>",
        data,
        "010110");
  check("not a number equals everything",
        "<TMPL_var (nan == 1)><TMPL_var (nan < 1)><TMPL_var (nan > 1)>"
        "<TMPL_var (nan != 1)>",
        data,
        "1000");
  check("not",
        "[<TMPL_var !n>][<TMPL_var !nope>][<TMPL_var !!n>]"
        "[<TMPL_var defined(!n)>]",
        data,
        "[][1][1][0]");
  check("arithmetic conditions",
        "<TMPL_if (n-5)>T<TMPL_else>F</TMPL_if>"
        "<TMPL_if !0>T<TMPL_else>F</TMPL_if>",
        data,
        "FT");
}

BOOST_AUTO_TEST_CASE(truth)
{
  const string text =
      "<TMPL_foreach v as i><TMPL_if i>1<TMPL_else>0</TMPL_if>"
      "</TMPL_foreach>";
  check("false values",
        text,
        hash({{"v", array({CDT(), "", 0, 0.0, CDT(CDT::ARRAY_VAL), CDT(CDT::HASH_VAL)})}}),
        "000000");
  check("true values",
        text,
        hash({{"v", array({"0", "0.0", " ", "false", -1, 0.5, array({0}), hash({{"k", 0}})})}}),
        "11111111");
  check("elsif",
        "<TMPL_foreach v as i><TMPL_if (i == 1)>a<TMPL_elsif (i == 2)>b"
        "<TMPL_elsif (i == 3)>c<TMPL_else>d</TMPL_if></TMPL_foreach>",
        hash({{"v", array({1, 2, 3, 4})}}),
        "abcd");
}

BOOST_AUTO_TEST_CASE(functions)
{
  const string nul("a\0b", 3);
  const string utf8 = "\xc3\xa4\xe2\x82\xac";  // two characters, five bytes
  const CDT data = hash({{"n", 5},
                         {"e", ""},
                         {"nul", nul},
                         {"utf8", utf8},
                         {"xml", "<a b=\"c\" d='e'>&amp;</a>"},
                         {"a", array({1, 2})},
                         {"h", hash({{"k", "<"}})}});
  check("defined",
        "<TMPL_var defined(n)><TMPL_var defined(e)><TMPL_var defined(nope)>"
        "<TMPL_var defined(n, nope)><TMPL_var DEFINED(n, e)>",
        data,
        "11001");
  check("size",
        "<TMPL_var size(n)>,<TMPL_var size(e)>,<TMPL_var size(nul)>,"
        "<TMPL_var size(utf8)>,<TMPL_var size(a)>,<TMPL_var size(h)>",
        data,
        "0,0,3,5,2,1");
  check("concat", "<TMPL_var concat(n, \"-\", nope, utf8, (n+1))>", data, "5-" + utf8 + "6");
  check("concat as a condition", "<TMPL_if concat(e, nope)>T<TMPL_else>F</TMPL_if>", data, "F");
  check("xmlescape",
        "<TMPL_var xmlescape(xml)>",
        data,
        "&lt;a b=&quot;c&quot; d=&apos;e&apos;&gt;&amp;amp;&lt;/a&gt;");
  check("xmlescape arguments",
        "<TMPL_var XMLESCAPE(\"<\", n, nope, concat(\"&\", \">\"))>",
        data,
        "&lt;5&amp;&gt;");
  check("nested functions",
        "<TMPL_var size(xmlescape(\"<\"))>,<TMPL_var concat(xmlescape(\"<\"), "
        "\"<\")>",
        data,
        "4,&lt;<");
  check("xmlescape in a loop",
        "<TMPL_foreach h as i><TMPL_var xmlescape(i.__key__, i)>"
        "</TMPL_foreach>",
        data,
        "k&lt;");
  check("NUL and UTF-8 values",
        "<TMPL_var nul><TMPL_var utf8><TMPL_var xmlescape(nul, utf8)>",
        data,
        nul + utf8 + nul + utf8);
  check("NUL and UTF-8 literal text",
        nul + utf8 + "<TMPL_var n>" + nul,
        data,
        nul + utf8 + "5" + nul);
  check("string literals", "<TMPL_var \"a'\\\"b\"><TMPL_var 'c\\n\\\\'>", data, "a'\"bc\n\\");
}

BOOST_AUTO_TEST_CASE(text)
{
  const CDT data = hash({{"a", array({1, 2})}, {"n", 1}});
  check("empty template", "", data, "");
  check("ordinary markup", "<a>&lt; < > </a><-b>\n", data, "<a>&lt; < > </a><-b>\n");
  check("whitespace trimming",
        "a \n<-TMPL_var n-> \n b <TMPL_var n> c\n<TMPL_foreach a as i ->\n"
        " <TMPL_var i>\n</TMPL_foreach>",
        data,
        "a1b 1 c\n1\n2\n");
  check("comment", "a<TMPL_comment>x <TMPL_var y></TMPL_comment>b", data, "ab");
  save("part.tmpl", "(<TMPL_var i>,<TMPL_var i.__counter__>,<TMPL_var n>)\n");
  check("include",
        "<TMPL_foreach a as i><TMPL_include \"part.tmpl\">"
        "</TMPL_foreach>",
        data,
        "(1,1,1)\n(2,2,1)\n");
  save("stop.tmpl", "<TMPL_if (i == 2)><TMPL_break></TMPL_if>");
  // A break ends the loop around the include
  check("break in an include",
        "<TMPL_foreach a as i>x<TMPL_include \"stop.tmpl\">y</TMPL_foreach>",
        data,
        "xyx");
}

BOOST_AUTO_TEST_CASE(syntax)
{
  const CDT data = hash({{"n", 1},
                         {"m", 0},
                         {"s", "x"},
                         {"ten", "10"},
                         {"a", array({7, 8})},
                         {"h", hash({{"k", "v"}})}});
  check("octal integers", "<TMPL_var 010>,<TMPL_var 08>", data, "8,0");
  check("real literals",
        "<TMPL_var 1.5>,<TMPL_var 1.>,<TMPL_var 2.5e-3>,<TMPL_var 1E5>",
        data,
        "1.5,1,0.0025,100000");
  check(
      "string escapes", "<TMPL_var \"\\x41\\101\\q\\u20ac\\t\\\\\">", data, "AAq\xe2\x82\xac\t\\");
  check("unary plus", "<TMPL_var +n>", data, "1");
  check("logical operators",
        "<TMPL_var (n && m)><TMPL_var (n || m)><TMPL_var (n AND s)>"
        "<TMPL_var (m or m)><TMPL_var (m && n || n)><TMPL_var (n || m && m)>",
        data,
        "011011");
  check("logical operators stop early", "<TMPL_var (m && s.x)><TMPL_var (n || s.x)>", data, "01");
  check("division",
        "<TMPL_var (3/2)>,<TMPL_var ((0-7)/2)>,<TMPL_var (3/2.0)>,"
        "<TMPL_var (ten/4)>,<TMPL_var (7 div 2)>,<TMPL_var ((0-7) mod 4)>,"
        "<TMPL_var (24/4/3)>,<TMPL_var (1+6/3)>",
        data,
        "1,-3,1.5,2,3,-3,2,3");
  check("text comparison",
        "<TMPL_var (s eq \"x\")><TMPL_var (s NE \"x\")><TMPL_var (10 lt 9)>"
        "<TMPL_var (10 gt 9)><TMPL_var (s le \"x\")><TMPL_var (s ge \"y\")>",
        data,
        "101010");
  check("function arguments without commas", "<TMPL_var concat(\"a\" n \"b\")>", data, "a1b");
  check("concat without arguments", "[<TMPL_var concat()>]", data, "[]");
  check("subscript in braces", "<TMPL_var h{\"k\"}><TMPL_var a{n}>", data, "v8");
  check("only one operand without parentheses", "<TMPL_if n > 5>big</TMPL_if>", data, " 5>big");
  check("elsif in unless",
        "<TMPL_unless n>a<TMPL_elsif m>b<TMPL_elsif s>c<TMPL_else>d"
        "</TMPL_unless>",
        data,
        "c");
  check("verbose",
        "a <TMPL_verbose> b <TMPL_var n> c <TMPL_if n> d </TMPL_if> e "
        "</TMPL_verbose> f",
        data,
        "a b1cde f");
  check("comment ends at the first closing tag",
        "<TMPL_comment>a<TMPL_comment>b</TMPL_comment>c",
        data,
        "c");
  check("no trimming before the end of the file", "a<TMPL_var n->\n", data, "a1\n");
}

BOOST_AUTO_TEST_CASE(moreFunctions)
{
  const string text = "a\"b\\/'<\n\t\x01\xc3\xa4";
  const CDT data = hash({{"t", text},
                         {"n", 5},
                         {"r", 0.5},
                         {"ten", "10"},
                         {"f", "netcdf"},
                         {"a", array({1, "2", CDT()})},
                         {"h", hash({{"b", "x"}, {"a", 1}})}});
  check("htmlescape", "<TMPL_var HTMLESCAPE(\"<'\\\"&>\", n)>", data, "&lt;&#39;&quot;&amp;&gt;5");
  check("urlescape",
        "<TMPL_var URLESCAPE(\"a b/c.d-e_f~&=?%+\", n, nope, r)>|<TMPL_var urlescape(t)>",
        data,
        "a+b/c.d-e_f%7E%26%3D%3F%25%2B50.5|a%22b%5C/%27%3C%0A%09%01%C3%A4");
  check("jsonescape",
        "<TMPL_var JSONESCAPE(t, n, nope, r)>",
        data,
        "a\\\"b\\\\/'<\\n\\t\\u0001\xc3\xa4"
        "5null0.5");
  check("json",
        "<TMPL_var JSON(a)><TMPL_var JSON(h)><TMPL_var JSON(ten)>"
        "<TMPL_var JSON(nope)><TMPL_var JSON(\"'\\\"\")>",
        data,
        "[1,\"2\",null]{\"a\":1,\"b\":\"x\"}\"10\"null\"'\\\"\"");
  check("a string stays a string after numeric use",
        "<TMPL_var (ten > 9)><TMPL_var (ten + 1)><TMPL_var (1 + ten)>"
        "<TMPL_var (3 - ten)><TMPL_var (2 * ten)><TMPL_var (ten / 5)>"
        "<TMPL_var (ten mod 4)><TMPL_var -ten><TMPL_var JSON(ten)>",
        data,
        "11111-7202210\"10\"");
  check("in_set",
        "<TMPL_var IN_SET(f, \"grib\", \"netcdf\")><TMPL_var in_set(f, \"x\")>"
        "<TMPL_var in_set(ten, 10)><TMPL_var in_set(ten, 10.0)>"
        "<TMPL_var in_set(n, 5.0)><TMPL_var in_set(n, \"5.0\")>"
        "<TMPL_var in_set(a, a)>",
        data,
        "1011100");
  check("substr",
        "<TMPL_var SUBSTR(\"foobar\", 2)>,<TMPL_var SUBSTR(\"foobar\", 2, 3)>,"
        "<TMPL_var SUBSTR(\"foobar\", 2, 3, \"123\")>,"
        "<TMPL_var SUBSTR(\"foobar\", 7)>,<TMPL_var SUBSTR(\"foobar\", 4, 9)>",
        data,
        "obar,oba,fo123r,,ar");
  check("obj_dump",
        "<TMPL_var OBJ_DUMP()>|<TMPL_var OBJ_DUMP(n, \"s\")>",
        hash({{"n", 5}}),
        "Global data object:\n\n   n = 5\n |Argument 1:\n5Argument 2:\n\"s\"");
}

// Numbers in strings are strings in JSON, also after the application has used them as numbers
BOOST_AUTO_TEST_CASE(numericStrings)
{
  const CDT data =
      hash({{"int", "12"}, {"zeros", "007"}, {"none", ""}, {"quote", "12\"},{\"x\":1"}});
  for (const char* name : {"int", "zeros", "none", "quote"})
    data[string(name)].GetFloat();
  check("json",
        "<TMPL_var JSON(int)><TMPL_var JSON(zeros)><TMPL_var JSON(none)><TMPL_var JSON(quote)>",
        data,
        "\"12\"\"007\"\"\"\"12\\\"},{\\\"x\\\":1\"");
  check("jsonescape",
        "<TMPL_var JSONESCAPE(int)><TMPL_var JSONESCAPE(quote)>",
        data,
        "1212\\\"},{\\\"x\\\":1");
  check("obj_dump", "<TMPL_var OBJ_DUMP(int)>", data, "Argument 1:\n\"12\"");
}

// The shortest text that gives the same number
BOOST_AUTO_TEST_CASE(realNumbers)
{
  const CDT data =
      hash({{"v", array({5.0, 1e15, 1e16, 1e20, 1e-4, 1e-7, 0.1 + 0.2, 123456789.125, -0.5})}});
  check("text",
        "<TMPL_foreach v as i><TMPL_var i> </TMPL_foreach>",
        data,
        "5 1000000000000000 1e+16 1e+20 0.0001 1e-07 0.30000000000000004 123456789.125 -0.5 ");
  check("json",
        "<TMPL_var JSON(v)>",
        data,
        "[5,1000000000000000,1e+16,1e+20,0.0001,1e-07,0.30000000000000004,123456789.125,-0.5]");
  check("arithmetic",
        "<TMPL_var (0.1+0.2)> <TMPL_var (1.0/3)> <TMPL_var (2.5*2)>",
        data,
        "0.30000000000000004 0.3333333333333333 5");
}

BOOST_AUTO_TEST_CASE(blocks)
{
  const CDT data = hash({{"n", "root"},
                         {"name", "b"},
                         {"three", 3},
                         {"a", array({hash({{"n", "x"}}), hash({{"n", "y"}})})}});
  check("block",
        "<TMPL_block \"b\">[<TMPL_var n>]</TMPL_block>-"
        "<TMPL_call \"b\"><TMPL_call name>",
        data,
        "-[root][root]");
  check("block arguments",
        "<TMPL_block \"b\" args(p, q)><TMPL_var p><TMPL_var q.n>"
        "<TMPL_foreach q as i><TMPL_var i.__key__><TMPL_var p></TMPL_foreach>;"
        "</TMPL_block><TMPL_foreach a as i>"
        "<TMPL_call \"b\" args(i.__counter__, i)></TMPL_foreach>",
        data,
        "1xn1;2yn2;");
  check("block in a loop",
        "<TMPL_foreach a as i><TMPL_block \"b\"><TMPL_var i.n></TMPL_block>"
        "<TMPL_call \"b\"><TMPL_call \"b\"></TMPL_foreach>",
        data,
        "xxyy");
  check("block outside a loop does not see the item",
        "<TMPL_block \"b\"><TMPL_var n>;</TMPL_block>"
        "<TMPL_foreach a as i><TMPL_call \"b\"></TMPL_foreach>",
        data,
        "root;root;");
  check("recursive block",
        "<TMPL_block \"b\" args(x)><TMPL_var x><TMPL_if (x > 0)>"
        "<TMPL_call \"b\" args((x - 1))></TMPL_if></TMPL_block>"
        "<TMPL_call \"b\" args(three)>",
        data,
        "3210");
  save("block.tmpl", "<TMPL_block \"b\"><TMPL_var n></TMPL_block>");
  check(
      "block of an included file", "<TMPL_include \"block.tmpl\"><TMPL_call \"b\">", data, "root");
  check("block called from an inner loop",
        "<TMPL_foreach a as i><TMPL_block \"b\"><TMPL_var i.n></TMPL_block>"
        "<TMPL_foreach i as j><TMPL_call \"b\"></TMPL_foreach></TMPL_foreach>",
        data,
        "xy");
  fails("unlimited recursion",
        "<TMPL_block \"b\">\n<TMPL_call \"b\"></TMPL_block><TMPL_call \"b\">",
        data,
        "text.tmpl:2:");
  fails("recursion in both branches",
        "<TMPL_block \"b\" args(x)><TMPL_if (x > 0)>"
        "<TMPL_call \"b\" args((x-1))><TMPL_call \"b\" args((x-1))></TMPL_if>"
        "</TMPL_block>\n<TMPL_call \"b\" args(100)>",
        data,
        "text.tmpl:1:");
  fails("unknown block", "\n\n<TMPL_call \"b\">", data, "text.tmpl:3:");
  fails("unknown computed block", "\n\n<TMPL_call n>", data, "text.tmpl:3:");
  fails("block defined twice",
        "<TMPL_block \"b\"></TMPL_block>\n<TMPL_block \"b\"></TMPL_block>",
        data,
        "text.tmpl:2:");
  fails("number of block arguments",
        "<TMPL_block \"b\" args(p)></TMPL_block>\n<TMPL_call \"b\">",
        data,
        "text.tmpl:2:");
  fails("break in a block",
        "<TMPL_foreach a as i>\n<TMPL_block \"b\"><TMPL_break></TMPL_block>"
        "</TMPL_foreach>",
        data,
        "text.tmpl:2:");
}

BOOST_AUTO_TEST_CASE(diagnostics)
{
  const CDT data = hash({{"n", 1}, {"s", "text"}, {"a", array({1, 2})}});
  const string at3 = "text.tmpl:3:";

  // Malformed templates
  fails("missing file", "<TMPL_include \"absent.tmpl\">", data, "absent.tmpl");
  fails("unclosed if", "a\n\n<TMPL_if n>\nb", data, at3);
  fails("wrong closing tag", "\n\n<TMPL_if n>\n</TMPL_foreach>", data, at3);
  fails("stray closing tag", "\n\n</TMPL_if>", data, at3);
  fails("stray else", "\n\n<TMPL_else>", data, at3);
  fails("unterminated tag", "\n\n<TMPL_var n", data, at3);
  fails("missing operand", "\n\n<TMPL_var (n + )>", data, at3);
  fails("two operands", "\n\n<TMPL_var n s>", data, at3);
  fails("unknown function", "\n\n<TMPL_var nosuch(n)>", data, at3);
  fails("unknown directive", "\n\n<TMPL_nosuch n>", data, at3);
  fails("foreach without alias", "\n\n<TMPL_foreach a></TMPL_foreach>", data, at3);
  fails("break outside a loop", "\n\n<TMPL_break>", data, at3);
  save("bad.tmpl", "\n<TMPL_var (>");
  fails("error in an include", "\n\n<TMPL_include \"bad.tmpl\">", data, "bad.tmpl:2:");

  fails("chained comparison", "\n\n<TMPL_var (n == 1 == 1)>", data, at3);
  fails("comment tag with an arrow", "\n\n<TMPL_comment ->x</TMPL_comment>", data, at3);
  fails("number of arguments", "\n\n<TMPL_var in_set(n)>", data, at3);
  save("empty.tmpl", "");
  fails("empty include", "\n\n<TMPL_include \"empty.tmpl\">", data, at3);
  save("cycle.tmpl", "<TMPL_include \"cycle.tmpl\">");
  fails("recursive include", "<TMPL_include \"cycle.tmpl\">", data, "include nesting limit");

  // Errors during rendering.
  fails("division by zero", "\n\n<TMPL_var (n / 0)>", data, at3);
  fails("modulo by zero", "\n\n<TMPL_var (n mod nope)>", data, at3);
  fails("integer overflow in division",
        "\n\n<TMPL_var ((-9223372036854775807 - 1) / -1)>",
        data,
        at3);
  fails("jsonescape of an array", "\n\n<TMPL_var jsonescape(a)>", data, at3);
  fails("field of a string", "\n\n<TMPL_var s.x>", data, at3);
  fails("field of a number", "\n\n<TMPL_if n.x></TMPL_if>", data, at3);
  fails("field of an array", "\n\n<TMPL_var a.x>", data, at3);
  fails("string key of an array", "\n\n<TMPL_var a[\"x\"]>", data, at3);
  fails("index of a string", "\n\n<TMPL_var s[0]>", data, at3);
  fails("error inside defined", "\n\n<TMPL_var defined(s.x)>", data, at3);
  fails("foreach over a string", "\n\n<TMPL_foreach s as i></TMPL_foreach>", data, at3);
  fails("error after a nested block",
        "<TMPL_foreach a as i>\n<TMPL_if n>\n</TMPL_if><TMPL_var i.x>"
        "</TMPL_foreach>",
        data,
        at3);
  save("runtime.tmpl", "\n<TMPL_var s.x>");
  fails("error while rendering an include",
        "\n\n<TMPL_include \"runtime.tmpl\">",
        data,
        "runtime.tmpl:2:");
}

BOOST_AUTO_TEST_CASE(loopLimit)
{
  CDT items(CDT::ARRAY_VAL);
  for (int i = 0; i < 1000; ++i)
    items.PushBack(CDT(i));
  const CDT data = hash({{"a", items}});
  const string twice = "<TMPL_foreach a as i>\n<TMPL_foreach a as j></TMPL_foreach></TMPL_foreach>";
  check("a million iterations", twice, data, string(1000, '\n'));
  // The limit is for one rendering in total, not for one loop
  TemplateFormatter::Limits limits;
  limits.iterations = 1001000;
  for (int i = 0; i < 2; ++i)
    BOOST_CHECK_EQUAL(renderText(twice, data, limits).size(), 1000);
  --limits.iterations;
  const auto problem = problemOf([&] { renderText(twice, data, limits); });
  BOOST_CHECK_EQUAL(problem.reason, "loop iteration limit exceeded");
  BOOST_CHECK_EQUAL(problem.line, "2");
}

BOOST_AUTO_TEST_CASE(errors)
{
  save("load.tmpl", "one\n  <TMPL_var nosuch(1)>\n");
  Problem e = problemOf([] { TemplateFormatter t("load.tmpl"); });
  BOOST_CHECK_EQUAL(e.file, "load.tmpl");
  BOOST_CHECK_EQUAL(e.line, "2");
  BOOST_CHECK_EQUAL(e.column, "13");  // the function, not the directive
  BOOST_CHECK_EQUAL(e.reason.find("unsupported function nosuch"), 0);
  BOOST_CHECK_EQUAL(e.what, "load.tmpl:2:13: " + e.reason);
  BOOST_CHECK_EQUAL(e.chain, "");

  save("render.tmpl", "\n\n<TMPL_if n><TMPL_var s.x></TMPL_if>");
  const TemplateFormatter broken("render.tmpl");
  e = problemOf([&] { broken.render(sample()); });
  BOOST_CHECK_EQUAL(e.file, "render.tmpl");
  BOOST_CHECK_EQUAL(e.line, "3");
  BOOST_CHECK_EQUAL(e.column, "12");

  e = problemOf([] { TemplateFormatter t("missing.tmpl"); });
  BOOST_CHECK_EQUAL(e.file, "missing.tmpl");
  BOOST_CHECK_EQUAL(e.line, "");
  BOOST_CHECK_EQUAL(e.what, "missing.tmpl: cannot find the file");

  // Every kind of unusable file is reported in the same way
  fs::create_directories("directory.tmpl");
  for (const char* name : {"", "directory.tmpl", "missing/x.tmpl"})
    BOOST_CHECK_EQUAL(problemOf([&] { TemplateFormatter t(name); }).file, name);

  // The innermost include comes first
  fs::create_directories("sub");
  save("outer.tmpl", "\n<TMPL_include \"sub/middle.tmpl\">");
  save("sub/middle.tmpl", "\n\n <TMPL_include \"inner.tmpl\">");
  save("sub/inner.tmpl", "<TMPL_var s.x>");
  const TemplateFormatter nested("outer.tmpl");
  save("sub/inner.tmpl", "<TMPL_var");
  for (const auto& error : {problemOf([&] { nested.render(sample()); }),
                            problemOf([] { TemplateFormatter t("outer.tmpl"); })})
  {
    BOOST_CHECK_EQUAL(error.file, "sub/inner.tmpl");
    BOOST_CHECK_EQUAL(error.line, "1");
    BOOST_CHECK_EQUAL(error.what,
                      "sub/inner.tmpl:1:1: " + error.reason +
                          " (included from sub/middle.tmpl:3:2, outer.tmpl:2:1)");
    BOOST_CHECK_EQUAL(error.chain, "sub/middle.tmpl:3:2, outer.tmpl:2:1");
  }

  save("lost.tmpl", "\n<TMPL_include \"nosuch.tmpl\">");
  e = problemOf([] { TemplateFormatter t("lost.tmpl"); });
  BOOST_CHECK_EQUAL(e.file, "lost.tmpl");
  BOOST_CHECK_EQUAL(e.line, "2");
  BOOST_CHECK_EQUAL(e.reason, "cannot find include file nosuch.tmpl");
}

// Lines end in \n, and columns count bytes
BOOST_AUTO_TEST_CASE(positions)
{
  save("position.tmpl", "\u00e4\u00e4\r\n\u00e4 <TMPL_var\r\n  (n +\r\n nosuch(1))>");
  Problem e = problemOf([] { TemplateFormatter t("position.tmpl"); });
  BOOST_CHECK_EQUAL(e.line, "4");
  BOOST_CHECK_EQUAL(e.column, "2");
  save("position.tmpl", "\u00e4\r\n\u20ac <TMPL_var s.x>");
  e = problemOf([] { TemplateFormatter("position.tmpl").render(sample()); });
  BOOST_CHECK_EQUAL(e.line, "2");
  BOOST_CHECK_EQUAL(e.column, "5");
}

BOOST_AUTO_TEST_CASE(output)
{
  save("good.tmpl", "[<TMPL_var n>]");
  save("bad.tmpl", "partial <TMPL_var n><TMPL_var s.x>");
  const TemplateFormatter good("good.tmpl"), bad("bad.tmpl");
  const CDT data = sample();

  string out = "before ";
  good.render(data, out);
  BOOST_CHECK_EQUAL(out, "before [1]");
  good.render(data, out);
  BOOST_CHECK_EQUAL(out, "before [1][1]");
  BOOST_CHECK_EQUAL(problemOf([&] { bad.render(data, out); }).line, "1");
  BOOST_CHECK_EQUAL(out, "before [1][1]");
}

BOOST_AUTO_TEST_CASE(compatibilityFunctions)
{
  save("good.tmpl", "[<TMPL_var n>]");
  save("bad.tmpl", "partial <TMPL_var s.x>");
  const CDT data = sample();
  TemplateFormatter formatter;
  BOOST_CHECK_EQUAL(problemOf([&] { formatter.render(data); }).what,
                    "TemplateFormatter: No template has been loaded");
  formatter.load_template("good.tmpl");
  string out = "before ", log;
  BOOST_CHECK_EQUAL(formatter.process(data, out, log), 0);
  BOOST_CHECK_EQUAL(out, "before [1]");
  BOOST_CHECK_EQUAL(log, "");
  std::ostringstream stream, messages;
  BOOST_CHECK_EQUAL(formatter.process(data, stream, messages), 0);
  BOOST_CHECK_EQUAL(stream.str(), "[1]");
  BOOST_CHECK_EQUAL(messages.str(), "");

  BOOST_CHECK_EQUAL(problemOf([&] { formatter.load_template("missing.tmpl"); }).file,
                    "missing.tmpl");
  BOOST_CHECK_EQUAL(formatter.render(data), "[1]");  // the old template remains

  const TemplateFormatter copy = formatter;
  formatter.load_template("bad.tmpl");
  BOOST_CHECK_EQUAL(copy.render(data), "[1]");
  const Problem e = problemOf([&] { formatter.process(data, out, log); });
  BOOST_CHECK_EQUAL(e.line, "1");
  BOOST_CHECK_EQUAL(out, "before [1]");
  BOOST_CHECK_EQUAL(log, e.what);
  problemOf([&] { formatter.process(data, stream, messages); });
  BOOST_CHECK_EQUAL(stream.str(), "[1]");
  BOOST_CHECK_EQUAL(messages.str(), e.what);
}

BOOST_AUTO_TEST_CASE(limits)
{
  const CDT data = sample();
  const string loop = "<TMPL_foreach a as i>x</TMPL_foreach>";
  TemplateFormatter::Limits options;
  options.iterations = 20;
  options.bytes = 20;
  BOOST_CHECK_EQUAL(renderText(loop, data, options), string(20, 'x'));
  options.iterations = 19;
  save("loop.tmpl", loop);
  string out = "kept";
  Problem e = problemOf([&] { TemplateFormatter("loop.tmpl").render(data, out, options); });
  BOOST_CHECK_EQUAL(e.reason, "loop iteration limit exceeded");
  BOOST_CHECK_EQUAL(out, "kept");
  options.iterations = 20;
  options.bytes = 19;
  e = problemOf([&] { TemplateFormatter("loop.tmpl").render(data, out, options); });
  BOOST_CHECK_EQUAL(e.reason, "output size limit exceeded");
  BOOST_CHECK_EQUAL(out, "kept");

  // Intermediate results count, too. Each call doubles the text.
  options = TemplateFormatter::Limits();
  options.bytes = 1'000'000;
  e = problemOf(
      [&]
      {
        renderText(
            "<TMPL_block \"b\" args(x)>\n<TMPL_call x args(CONCAT(x,x))>"
            "</TMPL_block><TMPL_call \"b\" args(\"b\")>",
            data,
            options);
      });
  BOOST_CHECK_EQUAL(e.reason, "unknown block bb");
  CDT names = sample();
  names["b"] = "b";
  e = problemOf(
      [&]
      {
        renderText(
            "<TMPL_block \"b\" args(x)>\n<TMPL_call b args(CONCAT(x,x))>"
            "</TMPL_block><TMPL_call \"b\" args(\"12345678\")>",
            names,
            options);
      });
  BOOST_CHECK_EQUAL(e.reason, "output size limit exceeded");
  BOOST_CHECK_EQUAL(e.line, "2");
}

// Run in a thread with a stack of one megabyte, which is small for a server.
// Sanitizers need more for the same work.
void onSmallStack(std::function<void()> function)
{
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
  constexpr std::size_t size = 16 << 20;
#else
  constexpr std::size_t size = 1 << 20;
#endif
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setstacksize(&attributes, size);
  pthread_t thread;
  auto run = [](void* f) -> void*
  {
    (*static_cast<std::function<void()>*>(f))();
    return nullptr;
  };
  if (pthread_create(&thread, &attributes, run, &function) != 0)
    throw std::runtime_error("cannot create a thread");
  pthread_join(thread, nullptr);
  pthread_attr_destroy(&attributes);
}

// The deepest templates that are accepted, and too deep ones
BOOST_AUTO_TEST_CASE(nesting)
{
  CDT data = sample();
  data["o"][0u] = 0;
  data["b"] = "b";
  // A block that calls itself inside as many loops as possible. The worst
  // expressions are deep and long.
  const string index = repeat("o[", 48) + "0" + repeat("]", 48);
  const string sum = repeat("SUBSTR(", 45) + "(n" + repeat("+n", 199) + ")" + repeat(",0)", 45);
  for (const string directive : {"foreach o as i", "if n", "unless nosuch"})
  {
    const string name = directive.substr(0, directive.find(' '));
    save("deep.tmpl",
         "<TMPL_block \"b\">" + repeat("<TMPL_" + directive + ">", 99) + "<TMPL_var " + index +
             "><TMPL_var " + sum + "><TMPL_call b>" + repeat("</TMPL_" + name + ">", 99) +
             "</TMPL_block><TMPL_call \"b\">");
    onSmallStack(
        [&]
        {
          const Problem e = problemOf([&] { TemplateFormatter("deep.tmpl").render(data); });
          BOOST_CHECK_EQUAL(e.reason, "nesting limit of directives and block calls exceeded");
          BOOST_CHECK_EQUAL(e.line, "1");
        });
  }

  auto loads = [&](const string& text)
  {
    string message;
    onSmallStack([&] { message = problemOf([&] { renderText(text, data); }).reason; });
    return message == "no error was thrown";
  };
  auto nested = [](int count)
  { return repeat("<TMPL_if n>", count) + repeat("</TMPL_if>", count); };
  BOOST_CHECK(loads(nested(100)));
  BOOST_CHECK(!loads(nested(101)));
  BOOST_CHECK(!loads(repeat("<TMPL_if n>", 100000)));
  BOOST_CHECK(!loads("<TMPL_var " + repeat("(", 100000) + ">"));
  BOOST_CHECK(!loads("<TMPL_var " + repeat("(", 51) + "n" + repeat(")", 51) + ">"));
  BOOST_CHECK(!loads("<TMPL_var (n" + repeat("+n", 100000) + ")>"));
  // The number of elsif branches is not limited
  BOOST_CHECK_EQUAL(renderText("<TMPL_if nosuch>" + repeat("<TMPL_elsif (n == 2)>x", 50000) +
                                   "<TMPL_elsif n>yes<TMPL_else>no</TMPL_if>",
                               data),
                    "yes");
}

// Loading takes time in proportion to the size
BOOST_AUTO_TEST_CASE(largeTemplate)
{
  const string text = repeat("<a><TMPL_var n></a>\n", 200000);
  const auto start = std::chrono::steady_clock::now();
  const auto size = renderText(text, sample()).size();
  const std::chrono::duration<double> time = std::chrono::steady_clock::now() - start;
  BOOST_CHECK_EQUAL(size, 9 * 200000);
  BOOST_CHECK(time.count() < 10);  // about 0.2 s, minutes if quadratic
}

// Numbers are always written and read in the C locale
BOOST_AUTO_TEST_CASE(locales)
{
  const char* found = nullptr;
  for (const char* name : {"fi_FI.utf8", "de_DE.utf8", "fr_FR.utf8", "sv_SE.utf8"})
    if (!found)
      found = std::setlocale(LC_ALL, name);
  if (!found)
  {
    BOOST_TEST_MESSAGE("No locale with a decimal comma is installed, test skipped");
    return;
  }
  CDT data = sample();
  data["text"] = "12.5";
  data["real"] = 1234.5;
  const string result = renderText(
      "<TMPL_if (text > 12.4)>1</TMPL_if> <TMPL_var (text * 2.5)> <TMPL_var 1.5> "
      "<TMPL_var real> <TMPL_var JSON(real)> <TMPL_var (real + 0.25)>",
      data);
  const double number = data["text"].GetFloat();
  std::setlocale(LC_ALL, "C");
  BOOST_CHECK_EQUAL(result, "1 31.25 1.5 1234.5 1234.5 1234.75");
  BOOST_CHECK_EQUAL(number, 12.5);
}

// Rendering leaves no trace in the data, and sees all changes
BOOST_AUTO_TEST_CASE(dataBetweenRenders)
{
  const string text =
      "<TMPL_if (number > 100)>big<TMPL_else>small</TMPL_if> "
      "<TMPL_var (number + 1)> <TMPL_var JSON(number)> "
      "<TMPL_var OBJ_DUMP(number)>";
  save("change.tmpl", text);
  const TemplateFormatter t("change.tmpl");
  CDT data = sample();
  const string first = t.render(data);
  BOOST_CHECK_EQUAL(first, "small 13 \"12\" Argument 1:\n\"12\"");
  BOOST_CHECK_EQUAL(t.render(data), first);
  BOOST_CHECK_EQUAL(data["number"].GetType(), CDT::STRING_VAL);
  data["number"].Concat("34");
  BOOST_CHECK_EQUAL(t.render(data), "big 1235 \"1234\" Argument 1:\n\"1234\"");
}

BOOST_AUTO_TEST_CASE(files)
{
  fs::create_directories("sub");
  save("main.tmpl",
       "<TMPL_include \"sub/a.tmpl\"><TMPL_include \"b.tmpl\">"
       "<TMPL_include \"b.tmpl\">");
  save("sub/a.tmpl", "<TMPL_include \"c.tmpl\">");
  save("sub/c.tmpl", "c");
  save("b.tmpl", "b");
  const TemplateFormatter t("main.tmpl");
  BOOST_CHECK(t.upToDate());
  save("sub/c.tmpl", "C");
  BOOST_CHECK(!t.upToDate());
  const TemplateFormatter again("main.tmpl");
  BOOST_CHECK(again.upToDate());
  fs::last_write_time("b.tmpl", fs::last_write_time("b.tmpl") - std::chrono::hours(1));
  BOOST_CHECK(!again.upToDate());  // an older file is a change, too
  const TemplateFormatter removed("main.tmpl");
  fs::remove("b.tmpl");
  BOOST_CHECK(!removed.upToDate());
}

BOOST_AUTO_TEST_CASE(includes)
{
  const CDT data = sample();
  fs::create_directories("tree/sub");
  save("tree/main.tmpl", "<TMPL_include \"sub/a.inc\">");
  save("tree/sub/a.inc", "<TMPL_include \"b.inc\">");
  save("tree/sub/b.inc", "sibling");
  BOOST_CHECK_EQUAL(TemplateFormatter("tree/main.tmpl").render(data), "sibling");
  // The directory of the outermost file comes first
  save("tree/b.inc", "outer");
  BOOST_CHECK_EQUAL(TemplateFormatter("tree/main.tmpl").render(data), "outer");
  // The working directory is not searched
  save("here.inc", "here");
  save("tree/here.tmpl", "<TMPL_include \"here.inc\">");
  BOOST_CHECK_EQUAL(problemOf([] { TemplateFormatter t("tree/here.tmpl"); }).reason,
                    "cannot find include file here.inc");

  save("tree/a..b", "dots");
  save("tree/dots.tmpl", "<TMPL_include \"a..b\">");
  BOOST_CHECK_EQUAL(TemplateFormatter("tree/dots.tmpl").render(data), "dots");
  for (const string name : {"..", "../here.inc", "sub/../b.inc", "sub/..", "/etc/hostname", ""})
  {
    save("tree/bad.tmpl", "<TMPL_include \"" + name + "\">");
    BOOST_CHECK_EQUAL(problemOf([] { TemplateFormatter t("tree/bad.tmpl"); })
                          .reason.find("expected a relative path"),
                      0);
  }

  // A file that exists but cannot be used stops the search
  fs::remove("tree/b.inc");
  fs::create_directories("tree/b.inc");
  Problem e = problemOf([] { TemplateFormatter t("tree/main.tmpl"); });
  BOOST_CHECK_EQUAL(e.reason, "cannot read tree/b.inc: not a regular file");
  BOOST_CHECK_EQUAL(e.file, "tree/sub/a.inc");
  fs::remove("tree/b.inc");
  if (geteuid() == 0)
  {
    BOOST_TEST_MESSAGE("The superuser can read every file, test skipped");
    return;
  }
  save("tree/b.inc", "secret");
  fs::permissions("tree/b.inc", fs::perms::none);
  e = problemOf([] { TemplateFormatter t("tree/main.tmpl"); });
  BOOST_CHECK_EQUAL(e.reason, "cannot read tree/b.inc: Permission denied");
  BOOST_CHECK_EQUAL(e.line, "1");
  fs::remove("tree/b.inc");
}

void inThreads(int count, const std::function<void(int)>& function)
{
  std::vector<std::thread> threads;
  for (int i = 0; i < count; ++i)
    threads.emplace_back(function, i);
  for (auto& thread : threads)
    thread.join();
}

// A template that uses the data in every possible way
void saveThorough(const string& name)
{
  save(name,
       "<TMPL_block \"b\" args(x)><TMPL_var XMLESCAPE(x)></TMPL_block>"
       "<TMPL_foreach a as i><TMPL_unless i.__first__>,</TMPL_unless>"
       "<TMPL_if (i.value > 3 && defined(i.name))><TMPL_var (i.value * 2)>"
       "<TMPL_else><TMPL_call \"b\" args(i.name)></TMPL_if><TMPL_var number>"
       "<TMPL_var (number div 5)><TMPL_var (number / 5)><TMPL_var -number>"
       "<TMPL_var (number mod 5)><TMPL_var (a + number)><TMPL_var !number>"
       "<TMPL_var IN_SET(number, i.value, 12)><TMPL_var (number lt i.value)>"
       "<TMPL_var SUBSTR(i.name, 0, number)>"
       "<TMPL_var a[(number - 1)].name><TMPL_var h[number]><TMPL_var size(a)>"
       "<TMPL_var JSON(nosuch)><TMPL_var JSONESCAPE(number, i.name)>"
       "<TMPL_call block args(number)></TMPL_foreach>"
       "<TMPL_foreach h as i><TMPL_var i.__key__><TMPL_var (i + 1)>"
       "</TMPL_foreach><TMPL_var CONCAT(number, n)><TMPL_var HTMLESCAPE(s)>"
       "<TMPL_var JSON(a)><TMPL_var OBJ_DUMP(h)><TMPL_var OBJ_DUMP()>");
}

CDT thoroughData()
{
  CDT data = sample();
  data["h"]["12"] = "34";
  data["h"]["x"] = "0.5";
  data["block"] = "b";
  return data;
}

BOOST_AUTO_TEST_CASE(sharedTemplate)
{
  saveThorough("shared.tmpl");
  const TemplateFormatter shared("shared.tmpl");
  const string expected = shared.render(thoroughData());
  std::atomic<int> wrong{0};

  // Each thread has its own data
  inThreads(4,
            [&](int)
            {
              const CDT data = thoroughData();
              for (int i = 0; i < 100; ++i)
                if (shared.render(data) != expected)
                  ++wrong;
            });
  BOOST_CHECK_EQUAL(wrong, 0);

  // All threads use the same data
  const CDT common = thoroughData();
  inThreads(4,
            [&](int)
            {
              for (int i = 0; i < 100; ++i)
                if (shared.render(common) != expected)
                  ++wrong;
            });
  BOOST_CHECK_EQUAL(wrong, 0);

  // The trees are different, but they have common nodes
  const CDT base = thoroughData();
  const std::vector<CDT> copies(4, base);
  inThreads(4,
            [&](int id)
            {
              for (int i = 0; i < 100; ++i)
                if (shared.render(copies[static_cast<std::size_t>(id)]) != expected)
                  ++wrong;
            });
  BOOST_CHECK_EQUAL(wrong, 0);
}

}  // namespace
