// RMG Wii U: exact vertex/fragment interface for one GLSL program. Pure string code (no GL), so it can be unit tested on the host.
#ifndef RMG_GLSL_WIIU_VARYINGS_H
#define RMG_GLSL_WIIU_VARYINGS_H

#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace wiiu_varyings {

inline bool isIdentChar(char c)
{
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

// Text without // and /* */ comments (line structure kept), so a name mentioned in a comment is not a use.
inline std::string stripComments(const std::string & text)
{
	std::string out;
	for (size_t i = 0; i < text.size(); ++i) {
		if (text.compare(i, 2, "//") == 0) {
			while (i < text.size() && text[i] != '\n')
				++i;
			if (i < text.size())
				out += '\n';
		} else if (text.compare(i, 2, "/*") == 0) {
			const size_t end = text.find("*/", i + 2);
			i = end == std::string::npos ? text.size() : end + 1;
		} else {
			out += text[i];
		}
	}
	return out;
}

// Number of whole-word occurrences of word in text (comments are not counted).
inline int countWord(const std::string & code, const std::string & word)
{
	const std::string text = stripComments(code);
	int count = 0;
	for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
		const bool left = at == 0 || !isIdentChar(text[at - 1]);
		const size_t end = at + word.size();
		const bool right = end >= text.size() || !isIdentChar(text[end]);
		if (left && right)
			++count;
	}
	return count;
}

// Lines of text, each without its line terminator. The text is split on '\n' only.
inline std::vector<std::string> splitLines(const std::string & text)
{
	std::vector<std::string> lines;
	size_t begin = 0;
	while (begin < text.size()) {
		size_t end = text.find('\n', begin);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(begin, end - begin);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		lines.push_back(line);
		begin = end + 1;
	}
	return lines;
}

// Text of a line after the optional leading blanks and the optional layout(...) and interpolation qualifiers.
// The keyword (IN, in, OUT, out) is returned in keyword, and the remainder (starting at the keyword) in rest.
inline bool parseInterface(const std::string & line, std::string & keyword, std::string & rest)
{
	keyword.clear();
	rest.clear();
	size_t at = line.find_first_not_of(" \t");
	if (at == std::string::npos)
		return false;
	std::string s = line.substr(at);
	if (s.compare(0, 6, "layout") == 0 && s.size() > 6 && !isIdentChar(s[6])) {
		const size_t close = s.find(')');
		if (close == std::string::npos)
			return false;
		s = s.substr(close + 1);
	}
	bool again = true;
	while (again) {
		again = false;
		const size_t b = s.find_first_not_of(" \t");
		if (b == std::string::npos)
			return false;
		s = s.substr(b);
		for (const char * q : {"noperspective", "flat", "smooth"}) {
			const std::string word(q);
			if (s.compare(0, word.size(), word) == 0 && (s.size() == word.size() || !isIdentChar(s[word.size()]))) {
				s = s.substr(word.size());
				again = true;
				break;
			}
		}
	}
	// A declaration: no parentheses, no commas (function parameter lists), exactly one ';' at the end.
	if (s.find_first_of("(),") != std::string::npos || s.find(';') == std::string::npos || s.find(';') != s.find_last_of(';'))
		return false;
	for (const char * kw : {"IN", "in", "OUT", "out"}) {
		const std::string word(kw);
		if (s.compare(0, word.size(), word) == 0 && (s.size() == word.size() || !isIdentChar(s[word.size()]))) {
			keyword = word;
			rest = s;
			return true;
		}
	}
	return false;
}

// Name of the declared variable: the identifier before ';' or '['.
inline std::string declName(const std::string & rest)
{
	size_t end = rest.find(';');
	if (end == std::string::npos)
		return "";
	const size_t bracket = rest.find('[');
	if (bracket != std::string::npos && bracket < end)
		end = bracket;
	while (end > 0 && std::isspace(static_cast<unsigned char>(rest[end - 1])))
		--end;
	size_t begin = end;
	while (begin > 0 && isIdentChar(rest[begin - 1]))
		--begin;
	return rest.substr(begin, end - begin);
}

// Rewrites the two texts so both stages have the same interface:
//  - a fragment input (IN/in) that the fragment never reads is removed;
//  - a vertex output (OUT/out) whose name is not a fragment input becomes a plain global of the same type (no OUT, no
//    layout, no interpolation qualifier), so main() still compiles and the output is not exported.
// Lines that are not interface declarations are copied unchanged. The version line and everything else stay intact.
// Returns the number of fragment inputs that still have no vertex output (the program will not link; the caller logs it).
inline int matchVaryings(std::string & vertex, std::string & fragment)
{
	const std::vector<std::string> fragLines = splitLines(fragment);
	std::map<std::string, bool> fragInputs;
	std::string fragOut;
	for (const std::string & line : fragLines) {
		std::string keyword, rest;
		if (parseInterface(line, keyword, rest) && (keyword == "IN" || keyword == "in")) {
			const std::string name = declName(rest);
			if (!name.empty() && countWord(fragment, name) <= 1)
				continue; // declared and never read
			if (!name.empty())
				fragInputs[name] = true;
		}
		fragOut += line;
		fragOut += '\n';
	}

	const std::vector<std::string> vertLines = splitLines(vertex);
	std::string vertOut;
	for (const std::string & line : vertLines) {
		std::string keyword, rest;
		if (parseInterface(line, keyword, rest) && (keyword == "OUT" || keyword == "out")) {
			const std::string name = declName(rest);
			if (!name.empty() && fragInputs.find(name) == fragInputs.end()) {
				std::string type = rest.substr(keyword.size()); // "  lowp vec4 name;"
				const size_t first = line.find_first_not_of(" \t");
				const std::string indent = first == std::string::npos ? std::string() : line.substr(0, first);
				size_t b = type.find_first_not_of(" \t");
				type = b == std::string::npos ? std::string() : type.substr(b);
				vertOut += indent + type + '\n';
				continue;
			}
		}
		vertOut += line;
		vertOut += '\n';
	}

	// The input texts end with a newline; keep them that way and do not add one where there was none.
	if (!fragment.empty() && fragment.back() != '\n' && !fragOut.empty())
		fragOut.pop_back();
	if (!vertex.empty() && vertex.back() != '\n' && !vertOut.empty())
		vertOut.pop_back();
	fragment = fragOut;
	vertex = vertOut;

	int unmatched = 0;
	for (const auto & input : fragInputs) {
		bool exported = false;
		for (const std::string & line : splitLines(vertex)) {
			std::string keyword, rest;
			if (parseInterface(line, keyword, rest) && (keyword == "OUT" || keyword == "out") && declName(rest) == input.first)
				exported = true;
		}
		if (!exported)
			++unmatched;
	}
	return unmatched;
}


// Wii U: the GX2 uniform block packs declarations in the order CafeGLSL is fed, and the virtual block offsets we get back
// do not follow declaration order for vec4 after vec2 (see the RMG Wii U notes). Sorting the top-level uniform declarations
// by size (arrays and matrices first, then vec4, vec3, vec2, scalars; samplers last; stable within a class) makes the
// delivered values match. Only top-level "uniform ...;" lines are moved; every other byte is kept.
inline int uniformSizeClass(const std::string & decl)
{
	// decl is a single declaration line; the type is the first identifier after "uniform" and optional precision.
	if (decl.find('[') != std::string::npos)
		return 0;
	size_t at = decl.find("uniform");
	if (at == std::string::npos)
		return 6;
	at += 7;
	std::string words[3];
	size_t w = 0;
	size_t i = at;
	while (i < decl.size() && w < 3) {
		while (i < decl.size() && (decl[i] == ' ' || decl[i] == '\t')) ++i;
		size_t b = i;
		while (i < decl.size() && isIdentChar(decl[i])) ++i;
		if (i == b) break;
		words[w++] = decl.substr(b, i - b);
	}
	std::string type = words[0];
	if (type == "lowp" || type == "mediump" || type == "highp") type = words[1];
	if (type.find("sampler") == 0) return 5;
	if (type == "mat2" || type == "mat3" || type == "mat4") return 0;
	if (type == "vec4" || type == "ivec4" || type == "uvec4" || type == "bvec4") return 1;
	if (type == "vec3" || type == "ivec3" || type == "uvec3" || type == "bvec3") return 2;
	if (type == "vec2" || type == "ivec2" || type == "uvec2" || type == "bvec2") return 3;
	return 4;
}

// The code of each line with // and /* */ comments and string literal contents replaced by blanks. The line count and the
// columns are kept, so a brace, a '#if' or a 'uniform' inside a comment or a string is not seen by the declaration sort.
inline std::vector<std::string> codeLines(const std::string & text)
{
	std::vector<std::string> lines = splitLines(text);
	bool inBlock = false;
	for (std::string & line : lines) {
		bool inString = false;
		for (size_t c = 0; c < line.size(); ++c) {
			if (inBlock) {
				if (line.compare(c, 2, "*/") == 0) {
					line[c] = ' ';
					line[c + 1] = ' ';
					++c;
					inBlock = false;
				} else {
					line[c] = ' ';
				}
			} else if (inString) {
				if (line[c] == '\\' && c + 1 < line.size()) {
					line[c] = ' ';
					line[c + 1] = ' ';
					++c;
				} else if (line[c] == '"') {
					inString = false;
				} else {
					line[c] = ' ';
				}
			} else if (line.compare(c, 2, "//") == 0) {
				for (size_t d = c; d < line.size(); ++d)
					line[d] = ' ';
				break;
			} else if (line.compare(c, 2, "/*") == 0) {
				line[c] = ' ';
				line[c + 1] = ' ';
				++c;
				inBlock = true;
			} else if (line[c] == '"') {
				inString = true;
				line[c] = ' ';
			}
		}
	}
	return lines;
}

inline void sortUniformDeclarations(std::string & text)
{
	const std::vector<std::string> lines = splitLines(text);
	const std::vector<std::string> code = codeLines(text);
	std::vector<std::string> decls;
	std::vector<std::string> declCodes;
	std::vector<std::string> out;
	int depth = 0;
	int ppDepth = 0;
	int firstDecl = -1;
	for (size_t n = 0; n < lines.size(); ++n) {
		const std::string & line = lines[n];
		const std::string & c = code[n];
		const size_t first = c.find_first_not_of(" \t");
		// Declarations inside #if/#ifdef/#ifndef blocks (any depth) stay where they are.
		const bool topLevel = depth == 0 && ppDepth == 0 && first != std::string::npos && c.compare(first, 8, "uniform ") == 0 &&
		                      c.find_last_of(';') != std::string::npos && c.find('(') == std::string::npos;
		if (first != std::string::npos && c[first] == '#') {
			if (c.compare(first, 3, "#if") == 0) ++ppDepth;
			else if (c.compare(first, 6, "#endif") == 0 && ppDepth > 0) --ppDepth;
		}
		if (topLevel) {
			if (firstDecl < 0) {
				firstDecl = static_cast<int>(out.size());
			}
			decls.push_back(line);
			declCodes.push_back(c);
		} else {
			out.push_back(line);
		}
		for (size_t k = 0; k < c.size(); ++k) {
			if (c[k] == '{') ++depth;
			else if (c[k] == '}') --depth;
		}
	}
	if (decls.size() < 2 || firstDecl < 0)
		return;
	std::vector<std::string> sorted;
	for (int cls = 0; cls <= 6; ++cls)
		for (size_t k = 0; k < decls.size(); ++k)
			if (uniformSizeClass(declCodes[k]) == cls)
				sorted.push_back(decls[k]);
	out.insert(out.begin() + firstDecl, sorted.begin(), sorted.end());
	std::string result;
	for (size_t k = 0; k < out.size(); ++k) {
		result += out[k];
		if (k + 1 < out.size())
			result += '\n';
	}
	if (!text.empty() && text.back() == '\n')
		result += '\n';
	text = result;
}

} // namespace wiiu_varyings

#endif // RMG_GLSL_WIIU_VARYINGS_H
