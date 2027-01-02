// ======================================================================
/*!
 * \brief A text template and its formatting with data
 *
 * A template file is parsed to a tree of Nodes, which contain Exprs. Rendering
 * walks the tree. The parts of this file are
 *
 *   - the parsed form of a template
 *   - error messages
 *   - files
 *   - parsing of expressions
 *   - parsing of templates
 *   - rendering
 *   - the public interface
 *
 * Template language:
 *
 *   <TMPL_var expression>
 *   <TMPL_if expression> <TMPL_elsif expression> <TMPL_else> </TMPL_if>
 *   <TMPL_unless expression> </TMPL_unless>, also with elsif and else
 *   <TMPL_foreach array as i> <TMPL_break> </TMPL_foreach>
 *   <TMPL_block "name" args(a, b)> </TMPL_block>, <TMPL_call "name" args(1, x)>
 *   <TMPL_include "file">
 *   <TMPL_comment> </TMPL_comment>
 *   <TMPL_verbose> </TMPL_verbose>, which trims white space around every tag
 *
 * A tag that begins with <- or ends with -> trims the white space on that side.
 */
// ======================================================================

#include "TemplateFormatter.h"
#include "Exception.h"
#include "StringConversion.h"
#include <sys/stat.h>
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Fmi
{
namespace
{
using std::string;
using View = std::string_view;

// The nesting limits keep the use of the stack clearly below one megabyte
constexpr unsigned maxNesting = 100;  // of directives and includes in a template
constexpr unsigned maxIncludes = 30;
constexpr unsigned maxExpressionDepth = 50;
constexpr unsigned maxTerms = 200;
constexpr unsigned maxRenderDepth = 400;  // of directives including those of called blocks

// ----------------------------------------------------------------------
// The parsed form of a template
// ----------------------------------------------------------------------

enum class Op
{
  Path,
  Argument,  // path that starts from a block argument
  Key,
  Index,
  Literal,
  Defined,
  Size,
  InSet,
  Substr,
  // Functions that produce text, see Renderer::write
  Concat,
  XmlEscape,
  HtmlEscape,
  UrlEscape,
  JsonEscape,
  Json,
  ObjDump,
  // Operators
  Not,
  Negate,
  Add,
  Subtract,
  Multiply,
  Divide,
  IntDivide,
  Modulo,
  And,
  Or,
  Greater,
  Less,
  Equal,
  Unequal,
  AtLeast,
  AtMost,
  TextGreater,
  TextLess,
  TextEqual,
  TextUnequal,
  TextAtLeast,
  TextAtMost
};

// Fields of a loop that are available with the loop alias, such as i.__first__
enum class LoopField : std::int64_t
{
  None,  // an ordinary name
  Value,
  Counter,
  Index,
  Key,
  First,
  Last,
  Inner,
  Odd,
  Even,
  Unknown  // spelled like a loop field, always undefined
};

struct Expr
{
  Op op;
  string name;
  CDT value;  // of a Literal
  // The index of an Argument, the LoopField of a Key, or for a Path the level of the loop whose
  // alias it starts from. The level of the outermost loop is one. Zero means that the name is
  // not an alias.
  std::int64_t number = 0;
  std::vector<Expr> args;
  explicit Expr(Op kind = Op::Path, string text = {}) : op(kind), name(std::move(text)) {}
};

enum class Kind
{
  Literal,
  Print,
  If,
  Unless,
  Each,
  Break,
  Include,
  Call
};

struct Location
{
  std::uint32_t source = 0;  // index in Program::sources
  std::uint32_t line = 0;
  std::uint32_t column = 0;
};

struct Node
{
  Kind kind;
  Location location;
  string text;
  Expr expression;
  std::vector<Node> body;
  // If and Unless: the elsif branches in order, each an If, and the else branch
  std::vector<Node> elsifs, alternative;
  std::int64_t level = 0;  // Each: see Expr::number
  // Call: the called block. When its name is computed the block is
  // Program::anyBlock and the first call argument is the name.
  std::size_t block = 0;
  Node(Kind k, Location where) : kind(k), location(where) {}
};

struct Block
{
  std::size_t parameters = 0;
  bool inLoop = false;  // defined inside a foreach
  std::vector<Node> body;
};

// One loaded file. A file that is included twice has two entries.
struct Source
{
  string name;  // as opened
  bool included = false;
  Location includedAt;
};

// Identifies one version of a file
struct FileStamp
{
  bool exists = false;
  std::int64_t seconds = 0;  // of the modification time
  std::int64_t nanoseconds = 0;
  std::int64_t size = 0;
  std::uint64_t device = 0;
  std::uint64_t inode = 0;

  FileStamp() = default;
  explicit FileStamp(const struct stat& info)
      : exists(true),
        seconds(info.st_mtim.tv_sec),
        nanoseconds(info.st_mtim.tv_nsec),
        size(info.st_size),
        device(info.st_dev),
        inode(info.st_ino)
  {
  }

  static FileStamp of(const string& path)
  {
    struct stat info{};
    return stat(path.c_str(), &info) == 0 ? FileStamp(info) : FileStamp();
  }

  bool operator==(const FileStamp& x) const
  {
    return exists == x.exists && seconds == x.seconds && nanoseconds == x.nanoseconds &&
           size == x.size && device == x.device && inode == x.inode;
  }
};

// A file as it was opened. The path can contain symbolic links, so its stamp
// changes also when a link is changed.
struct Dependency
{
  string path;  // absolute
  FileStamp stamp;
};

struct Program
{
  static constexpr std::size_t anyBlock = static_cast<std::size_t>(-1);
  std::vector<Node> nodes;
  std::vector<Block> blocks;
  std::map<string, std::size_t> blockNames;
  std::vector<Source> sources;
  std::vector<Dependency> dependencies;
};

// ----------------------------------------------------------------------
// Error messages
// ----------------------------------------------------------------------

// Of a place in a file, or of the whole file
string describe(const Program& program, const Location& location)
{
  string text = program.sources[location.source].name;
  if (location.line > 0)
    text += ":" + Fmi::to_string(location.line) + ":" + Fmi::to_string(location.column);
  return text;
}

[[noreturn]] void fail(const Program& program, const Location& location, const string& reason)
{
  string chain;
  for (const auto* source = &program.sources[location.source]; source->included;
       source = &program.sources[source->includedAt.source])
    chain += (chain.empty() ? "" : ", ") + describe(program, source->includedAt);

  string message = describe(program, location) + ": " + reason;
  if (!chain.empty())
    message += " (included from " + chain + ")";

  Fmi::Exception error(BCP, message);
  error.addParameter("Template", program.sources[location.source].name);
  if (location.line > 0)
  {
    error.addParameter("Line", Fmi::to_string(location.line));
    error.addParameter("Column", Fmi::to_string(location.column));
  }

  error.addParameter("Reason", reason);
  if (!chain.empty())
    error.addParameter("Included from", chain);
  throw error;
}

// ----------------------------------------------------------------------
// Files
// ----------------------------------------------------------------------

// Read a file and record its version. Returns false if there is no such file. A file that
// exists but cannot be read is an error at the given location.
bool read(Program& program, const string& path, const Location& location, string& text)
{
  auto unusable = [&](const string& why)
  { fail(program, location, "cannot read " + path + ": " + why); };
  auto reason = [] { return std::generic_category().message(errno); };
  // The version is taken first. If the file changes during the reading, it looks changed
  // afterwards.
  struct stat info{};
  if (stat(path.c_str(), &info) != 0)
  {
    if (errno == ENOENT || errno == ENOTDIR)
      return false;
    unusable(reason());
  }

  if (!S_ISREG(info.st_mode))
    unusable("not a regular file");
  std::ifstream in(path, std::ios::binary);
  if (!in)
    unusable(reason());
  text.resize(static_cast<std::size_t>(info.st_size));
  in.read(&text[0], static_cast<std::streamsize>(text.size()));
  if (in.bad())
    unusable("read error");
  text.resize(static_cast<std::size_t>(in.gcount()));

  // Independent of the working directory. The path is not simplified, since a/../b is not
  // always b when a is a symbolic link.
  program.dependencies.push_back({std::filesystem::absolute(path).string(), FileStamp(info)});
  return true;
}

// The text of a file
class SourceText
{
  std::uint32_t index = 0;            // in Program::sources
  std::vector<std::size_t> lines{0};  // where they start

 public:
  string text;

  SourceText(std::uint32_t source, string content) : index(source), text(std::move(content))
  {
    for (std::size_t i = 0; (i = text.find('\n', i)) != string::npos;)
      lines.push_back(++i);
  }

  Location where(std::size_t offset) const
  {
    const auto next = std::upper_bound(lines.begin(), lines.end(), offset);
    return {index,
            static_cast<std::uint32_t>(next - lines.begin()),
            static_cast<std::uint32_t>(offset - *(next - 1) + 1)};
  }

  // Of a part of the text
  Location where(View part) const
  {
    return where(static_cast<std::size_t>(part.data() - text.data()));
  }
};

// ----------------------------------------------------------------------
// Parsing of expressions
// ----------------------------------------------------------------------

string lower(View s)
{
  string out(s);
  for (char& c : out)
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  return out;
}

// White space inside tags and after a tag that ends in ->
constexpr View whitespace = " \t\r\n\f\v";
bool space(char c)
{
  return c != '\0' && whitespace.find(c) != View::npos;
}

// White space that <- removes before a tag
bool trimmable(char c)
{
  return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

bool digit(char c)
{
  return c >= '0' && c <= '9';
}

bool letter(char c)
{
  return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// Only lower case digits are valid
int hexDigit(char c)
{
  if (digit(c))
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  return -1;
}

void appendUtf8(unsigned code, string& out)
{
  if (code < 0x80)
    out += static_cast<char>(code);
  else if (code < 0x800)
  {
    out += static_cast<char>(0xC0 | (code >> 6));
    out += static_cast<char>(0x80 | (code & 0x3F));
  }

  else
  {
    out += static_cast<char>(0xE0 | (code >> 12));
    out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  }
}

// Names of the arguments of the block being parsed, in order
using Parameters = std::vector<string>;
// Aliases of the loops around the current position, outermost first
using Aliases = std::vector<string>;

LoopField loopField(const string& name)
{
  if (name.size() < 2 || name.compare(0, 2, "__") != 0 ||
      name.compare(name.size() - 2, 2, "__") != 0)
    return LoopField::None;
  static const std::map<string, LoopField> fields = {{"__value__", LoopField::Value},
                                                     {"__key__", LoopField::Key},
                                                     {"__counter__", LoopField::Counter},
                                                     {"__index__", LoopField::Index},
                                                     {"__first__", LoopField::First},
                                                     {"__last__", LoopField::Last},
                                                     {"__inner__", LoopField::Inner},
                                                     {"__odd__", LoopField::Odd},
                                                     {"__even__", LoopField::Even}};
  const auto it = fields.find(name);
  return it == fields.end() ? LoopField::Unknown : it->second;
}

// Parses the arguments of one directive. The input is a part of the source, so
// an error is reported at the place where the parsing stopped.
struct ExpressionParser
{
  View input;
  const SourceText& source;
  const Program& program;
  const Aliases& aliases;
  const Parameters* parameters = nullptr;  // null outside blocks
  unsigned depth = 0;
  unsigned terms = 0;

  [[noreturn]] void error(const string& why) const { error(why, input); }
  // The error is at the beginning of the given part of the source
  [[noreturn]] void error(const string& why, View at) const
  {
    const string near(at.substr(0, 40));
    fail(program, source.where(at), near.empty() ? why : why + " near '" + near + "'");
  }

  char peek() const { return input.empty() ? '\0' : input.front(); }
  void skip()
  {
    while (space(peek()))
      input.remove_prefix(1);
  }

  bool take(View token)
  {
    skip();
    if (input.substr(0, token.size()) != token)
      return false;
    input.remove_prefix(token.size());
    return true;
  }

  // Operators and keywords ignore case. A word operator does not have to end at a
  // word boundary.
  bool takeWord(View token)
  {
    skip();
    if (lower(input.substr(0, token.size())) != token)
      return false;
    input.remove_prefix(token.size());
    return true;
  }

  void require(View token)
  {
    if (!take(token))
      error("expected " + string(token));
  }

  void finish()
  {
    skip();
    if (!input.empty())
      error("unexpected input");
  }

  string identifier()
  {
    skip();
    const auto old = input;
    if (!letter(peek()))
      error("expected name");
    while (letter(peek()) || digit(peek()))
      input.remove_prefix(1);
    return string(old.substr(0, old.size() - input.size()));
  }

  bool atQuote()
  {
    skip();
    return peek() == '"' || peek() == '\'';
  }

  unsigned hexadecimal(int digits)
  {
    unsigned value = 0;
    for (; digits > 0; --digits)
    {
      const int d = hexDigit(peek());
      if (d < 0)
        error("invalid hexadecimal escape");
      value = value * 16 + static_cast<unsigned>(d);
      input.remove_prefix(1);
    }
    return value;
  }

  // One escape sequence, after the backslash
  void escape(string& result)
  {
    if (input.empty())
      error("unfinished escape");
    const char c = peek();
    if (c >= '0' && c <= '7')
    {
      int value = 0;
      for (int i = 0; i < 3; ++i)
      {
        if (peek() < '0' || peek() > '7')
          error("invalid octal escape");
        value = value * 8 + (peek() - '0');
        input.remove_prefix(1);
      }
      if (value > 255)
        error("octal escape out of range");
      result += static_cast<char>(value);
      return;
    }
    input.remove_prefix(1);
    switch (c)
    {
      case '8':
      case '9':
        error("invalid octal escape");
      case 'x':
      case 'X':
        result += static_cast<char>(hexadecimal(2));
        break;
      case 'u':
        appendUtf8(hexadecimal(4), result);
        break;
      case 'a':
        result += '\a';
        break;
      case 'b':
        result += '\b';
        break;
      case 'f':
        result += '\f';
        break;
      case 'n':
        result += '\n';
        break;
      case 'r':
        result += '\r';
        break;
      case 't':
        result += '\t';
        break;
      case 'v':
        result += '\v';
        break;
      default:
        result += c;
    }
  }

  string quoted()
  {
    if (!atQuote())
      error("expected quoted string");
    const char q = peek();
    input.remove_prefix(1);
    string result;
    while (!input.empty())
    {
      const char c = peek();
      input.remove_prefix(1);
      if (c == q)
        return result;
      if (c == '\\')
        escape(result);
      else
        result += c;
    }
    error("unfinished string");
  }

  static Expr literal(CDT value)
  {
    Expr e(Op::Literal);
    e.value = std::move(value);
    return e;
  }

  Expr number()
  {
    const auto old = input;
    auto digits = [this]
    {
      const auto before = input.size();
      while (digit(peek()))
        input.remove_prefix(1);
      return before != input.size();
    };
    bool real = false;
    digits();
    if (peek() == '.')
    {
      real = true;
      input.remove_prefix(1);
      digits();
    }
    if (peek() == 'e' || peek() == 'E')
    {
      real = true;
      input.remove_prefix(1);
      if (peek() == '+' || peek() == '-')
        input.remove_prefix(1);
      if (!digits())
        error("exponent has no digits");
    }
    const string text(old.substr(0, old.size() - input.size()));
    if (!real)  // a leading zero means octal, too large values saturate
      return literal(std::strtoll(text.c_str(), nullptr, 0));
    return literal(CDT(text.back() == '.' ? text + "0" : text).GetFloat());
  }

  // A function call after the opening parenthesis. Commas between arguments
  // are optional.
  Expr function(const string& id, View start)
  {
    struct Function
    {
      View name;
      Op op;
      std::size_t least, most;
    };
    constexpr auto any = static_cast<std::size_t>(-1);
    static constexpr Function functions[] = {{"defined", Op::Defined, 1, any},
                                             {"size", Op::Size, 1, 1},
                                             {"concat", Op::Concat, 0, any},
                                             {"xmlescape", Op::XmlEscape, 1, any},
                                             {"htmlescape", Op::HtmlEscape, 1, any},
                                             {"urlescape", Op::UrlEscape, 1, any},
                                             {"jsonescape", Op::JsonEscape, 1, any},
                                             {"json", Op::Json, 1, 1},
                                             {"in_set", Op::InSet, 2, any},
                                             {"substr", Op::Substr, 2, 4},
                                             {"obj_dump", Op::ObjDump, 0, any}};
    const string name = lower(id);
    const auto* f = std::find_if(std::begin(functions),
                                 std::end(functions),
                                 [&](const Function& x) { return x.name == name; });
    if (f == std::end(functions))
      error("unsupported function " + name, start);
    Expr e(f->op);
    while (!take(")"))
    {
      e.args.push_back(expression());
      if (take(",") && take(")"))
        error("expected expression after ,");
    }
    if (e.args.size() < f->least || e.args.size() > f->most)
      error("wrong number of arguments for " + name, start);
    return e;
  }

  Expr path(const string& id)
  {
    Expr e(Op::Path, id);
    if (parameters)
    {
      const auto it = std::find(parameters->begin(), parameters->end(), id);
      if (it != parameters->end())
      {
        e.op = Op::Argument;
        e.number = it - parameters->begin();
      }
    }
    if (e.op == Op::Path)  // the innermost loop with this alias
      e.number = std::find(aliases.rbegin(), aliases.rend(), id).base() - aliases.begin();
    for (;;)
    {
      if (take("."))
      {
        e.args.emplace_back(Op::Key, identifier());
        auto& key = e.args.back();
        key.number = static_cast<std::int64_t>(loopField(key.name));
      }
      else if (take("[") || take("{"))
      {
        const View close = input.data()[-1] == '[' ? "]" : "}";
        Expr index(Op::Index);
        index.args.push_back(expression());
        require(close);
        e.args.push_back(std::move(index));
      }
      else
        return e;
    }
  }

  Expr variableOrCall()
  {
    skip();
    const auto start = input;
    const auto id = identifier();
    return take("(") ? function(id, start) : path(id);
  }

  // A single operand. Directives accept only this without parentheses.
  Expr factor()
  {
    if (++depth > maxExpressionDepth)
      error("expression too deep");
    skip();
    Expr e;
    if (letter(peek()))
      e = variableOrCall();
    else if (digit(peek()))
      e = number();
    else if (atQuote())
      e = literal(quoted());
    else if (take("("))
    {
      e = expression();
      require(")");
    }
    else if (take("+"))
      e = factor();
    else if (peek() == '!' || peek() == '-')
    {
      e = Expr(peek() == '!' ? Op::Not : Op::Negate);
      input.remove_prefix(1);
      e.args.push_back(factor());
    }
    else
      error("expected expression");
    --depth;
    return e;
  }

  struct Operator
  {
    View text;
    Op op;
  };
  template <std::size_t N>
  const Operator* match(const Operator (&table)[N])
  {
    for (const auto& candidate : table)
      if (takeWord(candidate.text))
      {
        if (++terms > maxTerms)
          error("expression too long");
        return &candidate;
      }
    return nullptr;
  }

  static Expr binary(Op op, Expr lhs, Expr rhs)
  {
    Expr e(op);
    e.args.reserve(2);
    e.args.push_back(std::move(lhs));
    e.args.push_back(std::move(rhs));
    return e;
  }

  Expr product()
  {
    static constexpr Operator table[] = {
        {"*", Op::Multiply}, {"/", Op::Divide}, {"mod", Op::Modulo}, {"div", Op::IntDivide}};
    auto e = factor();
    while (const auto* o = match(table))
      e = binary(o->op, std::move(e), factor());
    return e;
  }

  Expr sum()
  {
    static constexpr Operator table[] = {{"+", Op::Add}, {"-", Op::Subtract}};
    auto e = product();
    while (const auto* o = match(table))
      e = binary(o->op, std::move(e), product());
    return e;
  }

  // Comparisons do not chain. The symbols compare numbers, the words text.
  Expr comparison()
  {
    static constexpr Operator table[] = {{"==", Op::Equal},
                                         {"!=", Op::Unequal},
                                         {">=", Op::AtLeast},
                                         {"<=", Op::AtMost},
                                         {">", Op::Greater},
                                         {"<", Op::Less},
                                         {"eq", Op::TextEqual},
                                         {"ne", Op::TextUnequal},
                                         {"ge", Op::TextAtLeast},
                                         {"le", Op::TextAtMost},
                                         {"gt", Op::TextGreater},
                                         {"lt", Op::TextLess}};
    auto e = sum();
    if (const auto* o = match(table))
      e = binary(o->op, std::move(e), sum());
    return e;
  }

  Expr conjunction()
  {
    static constexpr Operator table[] = {{"&&", Op::And}, {"and", Op::And}};
    auto e = comparison();
    while (match(table))
      e = binary(Op::And, std::move(e), comparison());
    return e;
  }

  Expr expression()
  {
    static constexpr Operator table[] = {{"||", Op::Or}, {"or", Op::Or}};
    auto e = conjunction();
    while (match(table))
      e = binary(Op::Or, std::move(e), conjunction());
    return e;
  }
};

// ----------------------------------------------------------------------
// Parsing of templates
// ----------------------------------------------------------------------

struct Tag
{
  string name;  // with a slash in closing tags, empty at the end of the file
  std::size_t begin = 0, end = 0;
  View arguments;
  bool trimBefore = false, trimAfter = false;  // <- and ->
};

// What surrounds the directive being parsed
struct Scope
{
  unsigned depth = 0;
  bool inLoop = false;  // a break is allowed
  Scope inner() const { return {depth + 1, inLoop}; }
};

// Parses one file. Included files are parsed by further objects.
class Parser
{
  Program& program;
  const SourceText source;
  // Where included files are searched: the directories of the including files,
  // outermost first, and of this file
  std::vector<string> directories;
  std::size_t pos = 0;
  bool verbose = false;  // white space is trimmed around every tag
  Aliases aliases;
  const Parameters* parameters = nullptr;  // null outside blocks

  [[noreturn]] void error(const Location& where, const string& why) const
  {
    fail(program, where, why);
  }

  [[noreturn]] void error(const Tag& t, const string& why) const
  {
    error(source.where(t.begin), why);
  }

  ExpressionParser arguments(const Tag& t) const
  {
    return {t.arguments, source, program, aliases, parameters};
  }

  Node node(Kind kind, const Tag& t) const { return Node(kind, source.where(t.begin)); }

  // Tags

  // The position of the > that ends the tag. A > inside brackets or quotes
  // does not end it.
  std::size_t endOfTag(const Tag& t, std::size_t i) const
  {
    const string& text = source.text;
    int level = 0;
    char quote = 0;
    for (; i < text.size(); ++i)
    {
      const char c = text[i];
      if (quote)
      {
        if (c == '\\')
          ++i;
        else if (c == quote)
          quote = 0;
      }
      else if (c == '"' || c == '\'')
        quote = c;
      else if (c == '(' || c == '[' || c == '{')
        ++level;
      else if (c == ')' || c == ']' || c == '}')
      {
        if (--level < 0)
          error(source.where(i), "unexpected delimiter");
      }
      else if (c == '>' && level == 0)
        return i;
    }
    error(t, "unterminated " + tagName(t));
  }

  // Find the next tag. Other markup is ordinary text.
  Tag scan() const
  {
    const View text(source.text);
    Tag t;
    for (t.begin = pos;; ++t.begin)
    {
      t.begin = text.find('<', t.begin);
      if (t.begin == View::npos)
        break;
      auto i = t.begin + 1;
      t.trimBefore = text.substr(i, 1) == "-";
      i += t.trimBefore ? 1 : 0;
      const bool closing = text.substr(i, 1) == "/";
      i += closing ? 1 : 0;
      if (lower(text.substr(i, 5)) != "tmpl_")
        continue;
      i += 5;
      const auto name = i;
      while (i < text.size() && letter(text[i]))
        ++i;
      t.name = (closing ? "/" : "") + lower(text.substr(name, i - name));
      const auto close = endOfTag(t, i);
      t.end = close + 1;
      t.arguments = text.substr(i, close - i);
      // An opening comment tag has no -> form
      t.trimAfter = t.name != "comment" && !t.arguments.empty() && t.arguments.back() == '-';
      if (t.trimAfter)
        t.arguments.remove_suffix(1);
      return t;
    }
    t = Tag();
    t.begin = t.end = text.size();
    t.arguments = text.substr(text.size());
    return t;
  }

  // Move to the end of the next tag. The text before it goes to the nodes.
  Tag next(std::vector<Node>& nodes)
  {
    const string& text = source.text;
    const Tag t = scan();
    auto end = t.begin;
    if (t.trimBefore || (verbose && !t.name.empty()))
      while (end > pos && trimmable(text[end - 1]))
        --end;
    if (end > pos)
    {
      nodes.emplace_back(Kind::Literal, source.where(pos));
      nodes.back().text = text.substr(pos, end - pos);
    }
    pos = t.end;
    const bool trim = t.trimAfter || t.name == "verbose" || (verbose && t.name != "/verbose");
    if (trim && t.name != "comment")
    {
      // White space that continues to the end of the file is not removed
      const auto rest = text.find_first_not_of(whitespace, pos);
      if (rest != string::npos)
        pos = rest;
    }
    return t;
  }

  static string tagName(const Tag& t)
  {
    if (t.name.empty())
      return "the end of the file";
    return t.name[0] == '/' ? "</TMPL_" + t.name.substr(1) + ">" : "<TMPL_" + t.name + ">";
  }

  // The error is reported at the opening tag
  void expectClosing(const Tag& stop, const Tag& opening) const
  {
    if (stop.name != "/" + opening.name)
      error(opening,
            "no </TMPL_" + opening.name + "> before " + tagName(stop) + " on line " +
                Fmi::to_string(source.where(stop.begin).line));
  }

  // Directives without arguments

  // The body of a comment is raw and ends at the first closing tag, so
  // comments do not nest. The closing tag has no <- or -> form.
  void comment(const Tag& t)
  {
    const View text(source.text);
    for (;;)
    {
      pos = text.find('<', pos);
      if (pos == View::npos)
        error(t, "unterminated comment");
      ++pos;
      if (lower(text.substr(pos, 13)) == "/tmpl_comment")
        break;
      // A < right after another < is not examined
      if (text.substr(pos, 1) == "<")
        ++pos;
    }
    const auto start = pos - 1;
    pos += 13;
    while (pos < text.size() && space(text[pos]))
      ++pos;
    if (text.substr(pos, 1) != ">")
      error(source.where(start), "malformed </TMPL_comment>");
    ++pos;
  }

  void verboseSection(const Tag& t, std::vector<Node>& out, const Scope& scope)
  {
    const bool old = std::exchange(verbose, true);
    const Tag stop = sequence(out, scope.inner());
    verbose = old;
    expectClosing(stop, t);
  }

  void breakLoop(const Tag& t, std::vector<Node>& out, const Scope& scope)
  {
    if (!scope.inLoop)
      error(t, "break outside foreach");
    out.push_back(node(Kind::Break, t));
  }

  // Directives with arguments

  // <TMPL_var expression>
  void print(const Tag& t, std::vector<Node>& out)
  {
    Node n = node(Kind::Print, t);
    n.expression = factor(t);
    out.push_back(std::move(n));
  }

  // <TMPL_if expression> or <TMPL_unless expression>
  void condition(const Tag& t, std::vector<Node>& out, const Scope& scope)
  {
    Node n = node(t.name == "if" ? Kind::If : Kind::Unless, t);
    n.expression = factor(t);
    Tag stop = sequence(n.body, scope.inner());
    while (stop.name == "elsif")
    {
      Node branch = node(Kind::If, stop);
      branch.expression = factor(stop);
      stop = sequence(branch.body, scope.inner());
      n.elsifs.push_back(std::move(branch));
    }
    if (stop.name == "else")
      stop = sequence(n.alternative, scope.inner());
    expectClosing(stop, t);
    out.push_back(std::move(n));
  }

  // The only argument is an expression
  Expr factor(const Tag& t) const
  {
    auto p = arguments(t);
    Expr e = p.factor();
    p.finish();
    return e;
  }

  // <TMPL_foreach variable as alias>
  void loop(const Tag& t, std::vector<Node>& out, const Scope& scope)
  {
    auto p = arguments(t);
    Node n = node(Kind::Each, t);
    n.expression = p.variableOrCall();
    if (lower(p.identifier()) != "as")
      p.error("expected as");
    aliases.push_back(p.identifier());
    n.level = static_cast<std::int64_t>(aliases.size());
    p.finish();
    const Tag stop = sequence(n.body, {scope.depth + 1, true});
    aliases.pop_back();
    expectClosing(stop, t);
    out.push_back(std::move(n));
  }

  // args(a, b) of a block definition
  static Parameters parameterNames(ExpressionParser& p)
  {
    Parameters names;
    if (!p.takeWord("args"))
      return names;
    p.require("(");
    if (p.take(")"))
      return names;
    do
    {
      const string id = p.identifier();
      if (std::find(names.begin(), names.end(), id) != names.end())
        p.error("duplicate argument " + id);
      names.push_back(id);
    } while (p.take(","));
    p.require(")");
    return names;
  }

  // <TMPL_block "name" args(a, b)>
  void block(const Tag& t, const Scope& scope)
  {
    if (parameters)
      error(t, "block inside a block");
    auto p = arguments(t);
    const string name = p.quoted();
    const Parameters names = parameterNames(p);
    p.finish();
    const auto index = program.blocks.size();
    if (!program.blockNames.emplace(name, index).second)
      error(t, "block " + name + " is already defined");
    program.blocks.emplace_back();
    program.blocks[index].parameters = names.size();
    program.blocks[index].inLoop = !aliases.empty();
    // The body may define other blocks through includes, so there can be no
    // reference to this one meanwhile. A break cannot leave the block.
    std::vector<Node> body;
    parameters = &names;
    const Tag stop = sequence(body, {scope.depth + 1, false});
    parameters = nullptr;
    expectClosing(stop, t);
    program.blocks[index].body = std::move(body);
  }

  // <TMPL_call "name" args(1, x)> or <TMPL_call variable args(1, x)>
  void call(const Tag& t, std::vector<Node>& out) const
  {
    auto p = arguments(t);
    Node n = node(Kind::Call, t);
    if (p.atQuote())
    {
      const string name = p.quoted();
      const auto it = program.blockNames.find(name);
      if (it == program.blockNames.end())
        error(t, "unknown block " + name);
      n.block = it->second;
    }
    else
    {
      n.block = Program::anyBlock;
      n.expression.args.push_back(p.path(p.identifier()));
    }
    std::size_t count = 0;
    if (p.takeWord("args"))
    {
      p.require("(");
      if (!p.take(")"))
      {
        do
        {
          n.expression.args.push_back(p.factor());
          ++count;
        } while (p.take(","));
        p.require(")");
      }
    }
    p.finish();
    if (n.block != Program::anyBlock && count != program.blocks[n.block].parameters)
      error(t, "wrong number of block arguments");
    out.push_back(std::move(n));
  }

  // <TMPL_include "name">
  void include(const Tag& t, std::vector<Node>& out, const Scope& scope)
  {
    auto p = arguments(t);
    const string name = p.quoted();
    p.finish();
    if (!isRelative(name))
      error(t, "expected a relative path without .. in include");
    if (directories.size() > maxIncludes)
      error(t, "include nesting limit");

    Node n = node(Kind::Include, t);
    for (const auto& directory : directories)
    {
      string path = directory + name;
      string text;
      if (!read(program, path, n.location, text))
        continue;
      if (text.empty())
        error(t, "empty include file " + path);
      Parser child(program, std::move(path), std::move(text), &n.location);
      child.directories.insert(child.directories.begin(), directories.begin(), directories.end());
      child.aliases = aliases;
      child.parse(n.body, scope.inner());
      out.push_back(std::move(n));
      return;
    }
    error(t, "cannot find include file " + name);
  }

  static bool isRelative(View name)
  {
    if (name.empty() || name.front() == '/')
      return false;
    for (std::size_t end = 0; end != View::npos;)
    {
      end = name.find('/');
      if (name.substr(0, end) == "..")
        return false;
      name.remove_prefix(end == View::npos ? name.size() : end + 1);
    }
    return true;
  }

  void directive(const Tag& t, std::vector<Node>& out, const Scope& scope)
  {
    if (t.name == "comment" || t.name == "verbose" || t.name == "break")
    {
      arguments(t).finish();
      if (t.name == "comment")
        comment(t);
      else if (t.name == "verbose")
        verboseSection(t, out, scope);
      else
        breakLoop(t, out, scope);
      return;
    }
    expectSpace(t);
    if (t.name == "var" || t.name == "udf")
      print(t, out);
    else if (t.name == "if" || t.name == "unless")
      condition(t, out, scope);
    else if (t.name == "foreach")
      loop(t, out, scope);
    else if (t.name == "include")
      include(t, out, scope);
    else if (t.name == "block")
      block(t, scope);
    else if (t.name == "call")
      call(t, out);
    else
      error(t, "unsupported directive " + t.name);
  }

  void expectSpace(const Tag& t) const
  {
    if (t.arguments.empty() || !space(t.arguments.front()))
      error(t, "expected space and arguments after " + t.name);
  }

  // Parse until the end of the file or a tag that the caller must handle
  Tag sequence(std::vector<Node>& out, const Scope& scope)
  {
    if (scope.depth > maxNesting)
      error(source.where(pos), "template nesting limit");
    for (;;)
    {
      const Tag t = next(out);
      if (t.name.empty() || t.name[0] == '/' || t.name == "else")
      {
        arguments(t).finish();
        return t;
      }
      if (t.name == "elsif")
      {
        expectSpace(t);
        return t;
      }
      directive(t, out, scope);
    }
  }

  // The whole file
  void parse(std::vector<Node>& nodes, const Scope& scope)
  {
    const Tag t = sequence(nodes, scope);
    if (!t.name.empty())
      error(t, "unexpected " + tagName(t));
  }

  Parser(Program& prog, string path, string text, const Location* includedAt)
      : program(prog), source(static_cast<std::uint32_t>(prog.sources.size()), std::move(text))
  {
    directories.push_back(path.substr(0, path.find_last_of('/') + 1));
    program.sources.emplace_back();
    program.sources.back().name = std::move(path);
    if (includedAt)
    {
      program.sources.back().included = true;
      program.sources.back().includedAt = *includedAt;
    }
  }

 public:
  static Program load(const string& path)
  {
    Program program;
    // For errors before the file has been read
    program.sources.emplace_back();
    program.sources[0].name = path;
    string text;
    if (!read(program, path, {}, text))
      fail(program, {}, "cannot find the file");
    program.sources.clear();
    Parser(program, path, std::move(text), nullptr).parse(program.nodes, {});
    return program;
  }
};

// ----------------------------------------------------------------------
// Rendering
// ----------------------------------------------------------------------

bool isContainer(const CDT& value)
{
  return value.GetType() == CDT::ARRAY_VAL || value.GetType() == CDT::HASH_VAL;
}

// The value of an expression: a reference to the data or the template, which avoids copying,
// or a computed value
class Value
{
  std::optional<CDT> computed;
  const CDT* reference = nullptr;

 public:
  Value() : computed(CDT()) {}
  explicit Value(const CDT& existing) : reference(&existing) {}
  explicit Value(CDT&& result) : computed(std::move(result)) {}
  const CDT& cdt() const { return computed ? *computed : *reference; }
};

// One active foreach. Frames live on the C++ stack of the rendering call.
struct Frame
{
  const Frame* parent;
  std::int64_t level;  // see Expr::number
  std::size_t size;
  std::size_t index = 0;
  const CDT* value = nullptr;
  const string* key = nullptr;  // null when looping over an array
};

Value loopField(const Frame& loop, LoopField field)
{
  const auto counter = static_cast<std::int64_t>(loop.index) + 1;
  const bool first = loop.index == 0;
  const bool last = !first && loop.index + 1 == loop.size;
  auto flag = [](bool on) { return on ? Value(CDT(1)) : Value(); };

  switch (field)
  {
    case LoopField::Value:
      return Value(*loop.value);
    case LoopField::Counter:
      return Value(CDT(counter));
    case LoopField::Index:
      return loop.key ? Value() : Value(CDT(counter - 1));
    case LoopField::Key:
      return loop.key ? Value(CDT(*loop.key)) : Value();
    case LoopField::First:
      return flag(first);
    case LoopField::Last:
      return flag(last);
    case LoopField::Inner:
      return flag(!first && !last);
    case LoopField::Odd:
      return flag(counter % 2 == 1);
    case LoopField::Even:
      return flag(counter % 2 == 0);
    case LoopField::None:
    case LoopField::Unknown:
      break;
  }

  return {};
}

// All state of one render call.
class Renderer
{
  const Program& program;
  const CDT& root;
  string& out;
  std::size_t iterationsLeft;
  std::size_t bytesLeft;
  unsigned depth = 0;
  const Value* arguments = nullptr;  // of the innermost block call
  Location location;                 // of the directive being rendered

  [[noreturn]] void error(const string& why) const { fail(program, location, why); }

  // Every byte of text passes one of these functions, except copies of single
  // values that are only compared or converted
  void charge(std::size_t bytes)
  {
    if (bytes > bytesLeft)
      error("output size limit exceeded");
    bytesLeft -= bytes;
  }

  void put(string& dest, View text)
  {
    charge(text.size());
    dest.append(text.data(), text.size());
  }

  void putValue(string& dest, const CDT& value)
  {
    const auto size = dest.size();
    value.AppendString(dest);
    charge(dest.size() - size);
  }

  // Read a hash field. A field of an undefined value is undefined, but a field of a scalar or an
  // array is an error.
  const CDT& field(const CDT& parent, const string& name) const
  {
    const auto type = parent.GetType();
    if (type != CDT::HASH_VAL && type != CDT::UNDEF)
      error("cannot read field '" + name + "' of a value that is not a hash");
    return parent.GetCDT(name);
  }

  const CDT& element(const CDT& parent, const CDT& index) const
  {
    static const CDT undefined;
    switch (index.GetType())
    {
      case CDT::INT_VAL:
      case CDT::REAL_VAL:
        break;
      case CDT::STRING_VAL:
        return field(parent, index.GetString());
      default:
        return undefined;
    }
    const auto number = index.GetInt();
    switch (parent.GetType())
    {
      case CDT::UNDEF:
        return undefined;
      case CDT::HASH_VAL:
        return parent.GetCDT(Fmi::to_string(number));
      case CDT::ARRAY_VAL:
        return number < 0 ? undefined : parent.GetCDT(static_cast<std::size_t>(number));
      default:
        error("cannot index a value that is not an array or a hash");
    }
  }

  // The first name is a loop alias, a field of the innermost loop value or a
  // field of the root data, in that order
  Value path(const Expr& expr, const Frame* loop)
  {
    auto step = expr.args.begin();
    Value value;
    if (expr.number > 0)
    {
      // There is no such loop if a block that was defined in one is called
      // outside it. The alias is then undefined.
      const Frame* alias = loop;
      while (alias && alias->level != expr.number)
        alias = alias->parent;
      const auto field =
          step == expr.args.end() ? LoopField::None : static_cast<LoopField>(step->number);
      if (field != LoopField::None)
        ++step;
      if (alias)
        value = field == LoopField::None ? Value(*alias->value) : loopField(*alias, field);
    }
    else
    {
      const CDT* found = loop ? &loop->value->GetCDT(expr.name) : nullptr;
      if (!found || found->GetType() == CDT::UNDEF)
        found = &root.GetCDT(expr.name);
      value = Value(*found);
    }
    follow(value, step, expr, loop);
    return value;
  }

  // Apply the remaining .name and [index] steps of a path
  void follow(Value& value,
              std::vector<Expr>::const_iterator step,
              const Expr& expr,
              const Frame* loop)
  {
    for (; step != expr.args.end(); ++step)
    {
      const CDT& parent = value.cdt();
      const CDT& child = step->op == Op::Key
                             ? field(parent, step->name)
                             : element(parent, evaluate(step->args.front(), loop).cdt());
      value = Value(child);
    }
  }

  // Numbers are compared as floating point. Unordered values count as equal.
  int compare(const Expr& expr, const Frame* loop)
  {
    const double difference = evaluate(expr.args[0], loop).cdt().GetFloat() -
                              evaluate(expr.args[1], loop).cdt().GetFloat();
    return difference < 0 ? -1 : difference > 0 ? 1 : 0;
  }

  int compareText(const Expr& expr, const Frame* loop)
  {
    const string left = evaluate(expr.args[0], loop).cdt().GetString();
    return left.compare(evaluate(expr.args[1], loop).cdt().GetString());
  }

  // Integers stay integers and wrap around
  CDT arithmetic(const Expr& expr, const Frame* loop)
  {
    const CDT left = evaluate(expr.args[0], loop).cdt().GetNumber();
    const CDT right = evaluate(expr.args[1], loop).cdt().GetNumber();
    if (left.GetType() == CDT::REAL_VAL || right.GetType() == CDT::REAL_VAL)
      return calculate(expr.op, left.GetFloat(), right.GetFloat());
    return calculate(expr.op, left.GetInt(), right.GetInt());
  }

  static double calculate(Op op, double left, double right)
  {
    switch (op)
    {
      case Op::Add:
        return left + right;
      case Op::Subtract:
        return left - right;
      case Op::Multiply:
        return left * right;
      default:
        return left / right;
    }
  }

  std::int64_t calculate(Op op, std::int64_t left, std::int64_t right) const
  {
    const auto a = static_cast<std::uint64_t>(left);
    const auto b = static_cast<std::uint64_t>(right);
    switch (op)
    {
      case Op::Add:
        return static_cast<std::int64_t>(a + b);
      case Op::Subtract:
        return static_cast<std::int64_t>(a - b);
      case Op::Multiply:
        return static_cast<std::int64_t>(a * b);
      default:
        return quotient(left, right);
    }
  }

  std::int64_t quotient(std::int64_t left, std::int64_t right) const
  {
    if (right == 0)
      error("integer division by zero");
    if (right == -1 && left == std::numeric_limits<std::int64_t>::min())
      error("integer overflow in division");
    return left / right;
  }

  std::int64_t integerDivision(const Expr& expr, const Frame* loop)
  {
    const auto left = evaluate(expr.args[0], loop).cdt().GetInt();
    const auto right = evaluate(expr.args[1], loop).cdt().GetInt();
    const auto result = quotient(left, right);
    return expr.op == Op::IntDivide ? result : left - result * right;
  }

  // Text is compared as text, and an array or a hash is not equal to anything
  static bool equal(const CDT& a, const CDT& b)
  {
    if (isContainer(a) || isContainer(b))
      return false;
    if (a.GetType() == CDT::STRING_VAL || b.GetType() == CDT::STRING_VAL)
      return a.GetString() == b.GetString();
    return a.GetFloat() == b.GetFloat();
  }

  // IN_SET(x, a, b, ...)
  bool inSet(const Expr& expr, const Frame* loop)
  {
    const Value value = evaluate(expr.args[0], loop);
    bool found = false;
    for (std::size_t i = 1; i < expr.args.size(); ++i)
      if (equal(value.cdt(), evaluate(expr.args[i], loop).cdt()))
        found = true;
    return found;
  }

  // SUBSTR(x, offset[, bytes[, replacement]]). Offsets are unsigned 32-bit byte offsets. With a
  // replacement the result is the whole text with the selected bytes replaced.
  CDT substring(const Expr& expr, const Frame* loop)
  {
    auto number = [&](std::size_t i)
    { return static_cast<std::uint32_t>(evaluate(expr.args[i], loop).cdt().GetInt()); };
    const string text = evaluate(expr.args[0], loop).cdt().GetString();
    const std::uint32_t offset = number(1);
    const bool limited = expr.args.size() > 2;
    const std::uint32_t bytes = limited ? number(2) : 0;
    const bool replace = expr.args.size() > 3;
    const string replacement = replace ? evaluate(expr.args[3], loop).cdt().GetString() : string();
    if (offset > text.size())
      return "";
    string result = replace ? text.substr(0, offset) + replacement
                            : text.substr(offset, limited ? bytes : string::npos);
    const std::uint32_t rest = offset + bytes;
    if (replace && rest <= text.size())
      result.append(text, rest, string::npos);
    charge(result.size());
    return result;
  }

  // Escaping for a value in the query string of a URL. Letters, digits and the characters
  // / . - _ are kept, a space becomes a plus sign, and every other byte becomes %XX in upper
  // case hexadecimal.
  void escapeUrl(const string& in, string& dest)
  {
    static const char* const digits = "0123456789ABCDEF";
    charge(in.size());
    for (const char c : in)
    {
      const auto byte = static_cast<unsigned char>(c);
      const bool letter = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z');
      const bool digit = (byte >= '0' && byte <= '9');
      if (letter || digit || c == '/' || c == '.' || c == '-' || c == '_')
        dest += c;
      else if (c == ' ')
        dest += '+';
      else
      {
        const char code[3] = {'%', digits[byte >> 4], digits[byte & 15]};
        put(dest, View(code, 3));
      }
    }
  }

  // XML and HTML escaping differ only in the apostrophe
  void escapeMarkup(const string& in, std::string_view apostrophe, string& dest)
  {
    const std::string_view text(in);
    std::size_t begin = 0;
    for (;;)
    {
      const auto end = text.find_first_of("<>&\"'", begin);
      put(dest, text.substr(begin, end - begin));
      if (end == string::npos)
        return;
      switch (text[end])
      {
        case '<':
          put(dest, "&lt;");
          break;
        case '>':
          put(dest, "&gt;");
          break;
        case '&':
          put(dest, "&amp;");
          break;
        case '"':
          put(dest, "&quot;");
          break;
        default:
          put(dest, apostrophe);
      }
      begin = end + 1;
    }
  }

  string dump(const Expr& expr, const Frame* loop)
  {
    string text;
    if (expr.args.empty())
    {
      text = "Global data object:\n";
      text += root.Dump(0, true);
    }
    for (std::size_t i = 0; i < expr.args.size(); ++i)
    {
      text += "Argument " + Fmi::to_string(i + 1) + ":\n";
      text += evaluate(expr.args[i], loop).cdt().Dump();
    }
    return text;
  }

  // The value as a condition. The operators that give true or false are
  // evaluated here.
  bool truth(const Expr& expr, const Frame* loop)
  {
    switch (expr.op)
    {
      case Op::Defined:
      {
        bool all = true;
        for (const auto& arg : expr.args)
          if (evaluate(arg, loop).cdt().GetType() == CDT::UNDEF)
            all = false;
        return all;
      }
      case Op::InSet:
        return inSet(expr, loop);
      case Op::Not:
        return !truth(expr.args[0], loop);
      case Op::And:
        return truth(expr.args[0], loop) && truth(expr.args[1], loop);
      case Op::Or:
        return truth(expr.args[0], loop) || truth(expr.args[1], loop);
      case Op::Greater:
        return compare(expr, loop) > 0;
      case Op::Less:
        return compare(expr, loop) < 0;
      case Op::Equal:
        return compare(expr, loop) == 0;
      case Op::Unequal:
        return compare(expr, loop) != 0;
      case Op::AtLeast:
        return compare(expr, loop) >= 0;
      case Op::AtMost:
        return compare(expr, loop) <= 0;
      case Op::TextGreater:
        return compareText(expr, loop) > 0;
      case Op::TextLess:
        return compareText(expr, loop) < 0;
      case Op::TextEqual:
        return compareText(expr, loop) == 0;
      case Op::TextUnequal:
        return compareText(expr, loop) != 0;
      case Op::TextAtLeast:
        return compareText(expr, loop) >= 0;
      case Op::TextAtMost:
        return compareText(expr, loop) <= 0;
      default:
        return evaluate(expr, loop).cdt().Nonzero();
    }
  }

  Value evaluate(const Expr& expr, const Frame* loop)
  {
    auto argument = [&](std::size_t i) { return evaluate(expr.args[i], loop); };

    switch (expr.op)
    {
      case Op::Path:
        return path(expr, loop);
      case Op::Argument:
      {
        Value value(arguments[expr.number].cdt());
        follow(value, expr.args.begin(), expr, loop);
        return value;
      }
      case Op::Literal:
        return Value(expr.value);
      case Op::Size:
        return Value(CDT(argument(0).cdt().Size()));
      case Op::Substr:
        return Value(substring(expr, loop));
      case Op::Concat:
      case Op::XmlEscape:
      case Op::HtmlEscape:
      case Op::UrlEscape:
      case Op::JsonEscape:
      case Op::Json:
      case Op::ObjDump:
      {
        string text;
        write(expr, loop, text);
        return Value(CDT(std::move(text)));
      }
      case Op::Not:
        // False is undefined, not zero
        return truth(expr, loop) ? Value(CDT(1)) : Value();
      case Op::Negate:
      {
        // Strings, arrays and hashes remain unchanged
        Value value = argument(0);
        const auto type = value.cdt().GetType();
        if (type != CDT::UNDEF && type != CDT::INT_VAL && type != CDT::REAL_VAL)
          return value;
        // Not a negation, because that would turn 0.0 to -0.0
        if (type == CDT::REAL_VAL)
          return Value(CDT(0 - value.cdt().GetFloat()));
        return Value(CDT(calculate(Op::Subtract, std::int64_t{0}, value.cdt().GetInt())));
      }
      case Op::Add:
      case Op::Subtract:
      case Op::Multiply:
      case Op::Divide:
        return Value(arithmetic(expr, loop));
      case Op::IntDivide:
      case Op::Modulo:
        return Value(CDT(integerDivision(expr, loop)));
      case Op::Defined:
      case Op::InSet:
      case Op::And:
      case Op::Or:
      case Op::Greater:
      case Op::Less:
      case Op::Equal:
      case Op::Unequal:
      case Op::AtLeast:
      case Op::AtMost:
      case Op::TextGreater:
      case Op::TextLess:
      case Op::TextEqual:
      case Op::TextUnequal:
      case Op::TextAtLeast:
      case Op::TextAtMost:
        return Value(CDT(truth(expr, loop)));
      case Op::Key:
      case Op::Index:
        break;  // only valid inside a path
    }
    error("invalid expression");
  }

  // Append the text of an expression without building intermediate values.
  void write(const Expr& expr, const Frame* loop, string& dest)
  {
    switch (expr.op)
    {
      case Op::Concat:
        for (const auto& arg : expr.args)
          write(arg, loop, dest);
        break;
      case Op::XmlEscape:
      case Op::HtmlEscape:
      {
        string raw;
        for (const auto& arg : expr.args)
          write(arg, loop, raw);
        escapeMarkup(raw, expr.op == Op::XmlEscape ? "&apos;" : "&#39;", dest);
        break;
      }
      case Op::UrlEscape:
      {
        string raw;
        for (const auto& arg : expr.args)
          write(arg, loop, raw);
        escapeUrl(raw, dest);
        break;
      }
      case Op::JsonEscape:
        for (const auto& arg : expr.args)
        {
          const Value value = evaluate(arg, loop);
          if (isContainer(value.cdt()))
            error("jsonescape cannot print an array or a hash");
          put(dest, value.cdt().GetJSON(false));
        }
        break;
      case Op::Json:
        put(dest, evaluate(expr.args[0], loop).cdt().GetJSON());
        break;
      case Op::ObjDump:
        put(dest, dump(expr, loop));
        break;
      default:
        putValue(dest, evaluate(expr, loop).cdt());
    }
  }

  void each(const Node& node, const Frame* parent)
  {
    const Value source = evaluate(node.expression, parent);
    const CDT& items = source.cdt();
    // Numbers and undefined values have size zero
    const std::size_t size = items.Size();
    if (size == 0)
      return;

    Frame loop{parent, node.level, size};
    auto iterate = [&]
    {
      if (iterationsLeft == 0)
      {
        location = node.location;
        error("loop iteration limit exceeded");
      }
      --iterationsLeft;
      return run(node.body, &loop);
    };

    if (items.GetType() == CDT::ARRAY_VAL)
    {
      for (; loop.index < size; ++loop.index)
      {
        loop.value = &items.GetCDT(loop.index);
        if (!iterate())
          return;
      }
    }
    else if (items.GetType() == CDT::HASH_VAL)
    {
      const auto end = items.End();
      for (auto it = items.Begin(); it != end; ++it, ++loop.index)
      {
        loop.key = &it->first;
        loop.value = &it->second;
        if (!iterate())
          return;
      }
    }
    else
      error("cannot loop over a string");
  }

  // The arguments are evaluated in the scope of the caller. A block that is
  // defined outside loops does not see the loops of the caller.
  void call(const Node& node, const Frame* loop)
  {
    const auto& args = node.expression.args;
    auto index = node.block;
    std::size_t first = 0;
    if (index == Program::anyBlock)
    {
      const string name = evaluate(args[first++], loop).cdt().GetString();
      const auto it = program.blockNames.find(name);
      if (it == program.blockNames.end())
        error("unknown block " + name);
      index = it->second;
    }
    const Block& block = program.blocks[index];
    if (args.size() - first != block.parameters)
      error("wrong number of block arguments");
    // Recursive blocks can branch, so calls share the budget of loops
    if (iterationsLeft == 0)
      error("loop iteration limit exceeded");
    --iterationsLeft;

    std::vector<Value> values;
    values.reserve(block.parameters);
    for (std::size_t i = first; i < args.size(); ++i)
      values.push_back(evaluate(args[i], loop));

    const Value* caller = std::exchange(arguments, values.data());
    run(block.body, block.inLoop ? loop : nullptr);
    arguments = caller;
  }

 public:
  Renderer(const Program& tmpl,
           const CDT& input,
           const TemplateFormatter::Limits& limits,
           string& output)
      : program(tmpl),
        root(input),
        out(output),
        iterationsLeft(limits.iterations),
        bytesLeft(limits.bytes)
  {
  }

  void render() { run(program.nodes, nullptr); }

 private:
  // The part of an if or unless that applies
  const std::vector<Node>& branch(const Node& node, const Frame* loop)
  {
    if (truth(node.expression, loop) == (node.kind == Kind::If))
      return node.body;
    for (const auto& elsif : node.elsifs)
    {
      location = elsif.location;
      if (truth(elsif.expression, loop))
        return elsif.body;
    }
    return node.alternative;
  }

  // Returns false when a break must end the innermost loop
  bool run(const std::vector<Node>& nodes, const Frame* loop)
  {
    if (depth == maxRenderDepth)
      error("nesting limit of directives and block calls exceeded");
    ++depth;
    const bool finished = runAll(nodes, loop);
    --depth;
    return finished;
  }

  bool runAll(const std::vector<Node>& nodes, const Frame* loop)
  {
    for (const auto& node : nodes)
    {
      location = node.location;
      switch (node.kind)
      {
        case Kind::Literal:
          put(out, node.text);
          break;
        case Kind::Print:
          write(node.expression, loop, out);
          break;
        case Kind::If:
        case Kind::Unless:
          if (!run(branch(node, loop), loop))
            return false;
          break;
        case Kind::Each:
          each(node, loop);
          break;
        case Kind::Break:
          return false;
        case Kind::Include:
          if (!run(node.body, loop))
            return false;
          break;
        case Kind::Call:
          call(node, loop);
          break;
      }
    }
    return true;
  }
};

}  // namespace

// ----------------------------------------------------------------------
// The public interface
// ----------------------------------------------------------------------

struct TemplateFormatter::Impl
{
  Program program;
};

TemplateFormatter::TemplateFormatter() : itsImpl(std::make_shared<const Impl>()) {}

TemplateFormatter::TemplateFormatter(const std::filesystem::path& theFilename)
    : itsImpl(std::make_shared<const Impl>(Impl{Parser::load(theFilename.string())}))
{
}

std::string TemplateFormatter::render(const CDT& theData) const
{
  std::string output;
  render(theData, output);
  return output;
}

void TemplateFormatter::render(const CDT& theData, std::string& theOutput) const
{
  render(theData, theOutput, Limits());
}

void TemplateFormatter::render(const CDT& theData,
                               std::string& theOutput,
                               const Limits& theLimits) const
{
  if (itsImpl->program.sources.empty())
    throw Fmi::Exception(BCP, "TemplateFormatter: No template has been loaded");

  const auto size = theOutput.size();
  try
  {
    Renderer(itsImpl->program, theData, theLimits, theOutput).render();
  }

  catch (...)
  {
    theOutput.resize(size);
    throw;
  }
}

bool TemplateFormatter::upToDate() const
{
  const auto& files = itsImpl->program.dependencies;
  return std::all_of(files.begin(),
                     files.end(),
                     [](const auto& file) { return FileStamp::of(file.path) == file.stamp; });
}

void TemplateFormatter::load_template(const std::string& theFilename)
{
  *this = TemplateFormatter(theFilename);
}

int TemplateFormatter::process(const CDT& theData,
                               std::string& theOutput,
                               std::string& theLog) const
{
  try
  {
    render(theData, theOutput);
    return 0;
  }

  catch (const std::exception& e)
  {
    theLog += e.what();
    throw;
  }
}

int TemplateFormatter::process(const CDT& theData,
                               std::ostream& theOutput,
                               std::ostream& theLog) const
{
  try
  {
    const std::string text = render(theData);
    theOutput.write(text.data(), static_cast<std::streamsize>(text.size()));
    return 0;
  }

  catch (const std::exception& e)
  {
    theLog << e.what();
    throw;
  }
}

}  // namespace Fmi
