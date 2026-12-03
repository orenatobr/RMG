// Host test for the Wii U exact-interface rewrite (glsl_WiiUVaryings.h). Build: clang++ -std=c++14 -I<GLSL dir> wiiu_varyings_test.cpp
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "glsl_WiiUVaryings.h"
#include "wiiu_varyings_sources.inc"

using namespace wiiu_varyings;

static std::string escaped(const std::string & s, size_t n)
{
	std::string out;
	for (size_t i = 0; i < s.size() && i < n; ++i) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (c == '\n') out += "\\n";
		else if (c == '\r') out += "\\r";
		else if (c == '\t') out += "\\t";
		else if (c < 0x20 || c > 0x7e) { char b[8]; std::snprintf(b, sizeof(b), "\\x%02x", c); out += b; }
		else out += static_cast<char>(c);
	}
	return out;
}

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); } } while (0)

// Interface summary of a text: names declared with IN/in or OUT/out.
static void interfaceNames(const std::string & text, std::vector<std::string> & ins, std::vector<std::string> & outs)
{
	for (const std::string & line : splitLines(text)) {
		std::string keyword, rest;
		if (parseInterface(line, keyword, rest)) {
			if (keyword == "IN" || keyword == "in") ins.push_back(declName(rest));
			else outs.push_back(declName(rest));
		}
	}
}


// Variants: tab indentation, CRLF line ends, a fragment parameter-list line, and a comment that names an input.
static void variantChecks()
{
	// Parameter list: the line "in highp vec2 vWrap, in highp vec2 vClamp," is not a declaration.
	std::string frag = "#version 330 core\nuniform sampler2D uTex;\nin highp vec2 vWrap, in highp vec2 vClamp);\nin highp vec2 vTex;\n"
	                   "// vOther is mentioned only in this comment\nout lowp vec4 fragColor;\nvoid main() { fragColor = texture(uTex, vTex); }\n";
	std::string vert = "#version 330 core\nout highp vec2 vTex;\nout highp vec2 vOther;\nlayout(location = 3) noperspective out lowp vec4 vColor;\n"
	                   "void main() { vTex = vec2(0.0); vOther = vec2(1.0); }\n";
	matchVaryings(vert, frag);
	CHECK(frag.find("vWrap, in highp") != std::string::npos, "parameter-list line must be kept");
	CHECK(frag.find("in highp vec2 vTex;") != std::string::npos, "used input must be kept");
	CHECK(vert.find("out highp vec2 vOther") == std::string::npos && vert.find("highp vec2 vOther;") != std::string::npos,
	      "comment-only name must not keep the output (vOther becomes a global)");
	CHECK(vert.find("out highp vec2 vTex;") != std::string::npos, "used output stays an output");
	CHECK(vert.find("lowp vec4 vColor;") != std::string::npos && vert.find("layout(location = 3)") == std::string::npos,
	      "unused output becomes a plain global");
	// CRLF and tabs: same result as with LF and spaces.
	std::string vertCrlf = "#version 330 core\r\n\tout highp vec2 vTex;\r\n\tout lowp vec4 vColor;\r\nvoid main() { vTex = vec2(0.0); vColor = vec4(0.0); }\r\n";
	std::string fragCrlf = "#version 330 core\r\n\tin highp vec2 vTex;\r\n\tout lowp vec4 fragColor;\r\nvoid main() { fragColor = vec4(vTex, 0.0, 1.0); }\r\n";
	const int unmatched = matchVaryings(vertCrlf, fragCrlf);
	CHECK(unmatched == 0, "CRLF tab case must match");
	CHECK(vertCrlf.find('\r') == std::string::npos && fragCrlf.find('\r') == std::string::npos, "CR must be removed");
	CHECK(vertCrlf.find("\tout highp vec2 vTex;") != std::string::npos && vertCrlf.find("\tlowp vec4 vColor;") != std::string::npos, "tab-indented used output stays, unused becomes a global");
	// A fragment input with no vertex output is counted, not hidden.
	std::string v2 = "#version 330 core\nvoid main() { }\n", f2 = "#version 330 core\nin lowp float vNumLights;\nout lowp vec4 fragColor;\nvoid main() { fragColor = vec4(vNumLights); }\n";
	CHECK(matchVaryings(v2, f2) == 1, "unmatched input must be reported");
	std::printf("variant checks done\n");
}


int main()
{
	variantChecks();
	// Programs with a vertex and a fragment source in the dump: pair them by program id (type 0x8b31 = vertex, 0x8b30 = fragment).
	for (const DumpedSource & v : kDumpedSources) {
		if (std::strcmp(v.type, "8b31") != 0) continue;
		for (const DumpedSource & f : kDumpedSources) {
			if (std::strcmp(f.type, "8b30") != 0 || f.program != v.program) continue;
			std::string vs = v.text, fs = f.text;
			const std::string vs0 = vs, fs0 = fs;
			matchVaryings(vs, fs);
			std::printf("program %u (vertex %u, fragment %u)\n", v.program, v.shader, f.shader);
			std::printf("  vertex first 120: %s\n", escaped(vs, 120).c_str());
			std::printf("  fragment first 120: %s\n", escaped(fs, 120).c_str());
			// version line intact
			CHECK(vs.compare(0, 17, "#version 330 core") == 0, "vertex version line");
			CHECK(fs.compare(0, 17, "#version 330 core") == 0, "fragment version line");
			CHECK(vs0.substr(0, vs0.find('\n')) == vs.substr(0, vs.find('\n')), "vertex first line changed");
			CHECK(fs0.substr(0, fs0.find('\n')) == fs.substr(0, fs.find('\n')), "fragment first line changed");
			// no control characters or bytes outside printable ASCII (besides newline)
			for (unsigned char c : vs) CHECK(c == '\n' || c == '\t' || (c >= 0x20 && c <= 0x7e), "vertex control byte 0x%02x", c);
			for (unsigned char c : fs) CHECK(c == '\n' || c == '\t' || (c >= 0x20 && c <= 0x7e), "fragment control byte 0x%02x", c);
			// interfaces: vertex OUT names == fragment IN names (after the rewrite)
			std::vector<std::string> vIn, vOut, fIn, fOut;
			interfaceNames(vs, vIn, vOut);
			interfaceNames(fs, fIn, fOut);
			for (const std::string & o : vOut) {
				bool found = false;
				for (const std::string & i : fIn) found = found || i == o;
				CHECK(found, "vertex output %s is not a fragment input", o.c_str());
			}
			for (const std::string & i : fIn) {
				bool found = false;
				for (const std::string & o : vOut) found = found || o == i;
				CHECK(found, "fragment input %s has no vertex output", i.c_str());
			}
			// idempotence
			std::string vs2 = vs, fs2 = fs;
			matchVaryings(vs2, fs2);
			CHECK(vs2 == vs, "vertex not idempotent");
			CHECK(fs2 == fs, "fragment not idempotent");
			std::printf("  vertex OUT %zu, fragment IN %zu\n", vOut.size(), fIn.size());
		}
	}
	std::printf("%s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
	return failures == 0 ? 0 : 1;
}
