#include "RaceMenuStudio.h"

#include "AtomicWrite.h"
#include "ConfigScanner.h"
#include "TimeMachine.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hub
{
	namespace
	{
		namespace fs = std::filesystem;

		constexpr int kMaxJsonDepth = 64;
		constexpr std::size_t kMaxPresetBytes = 64u * 1024u * 1024u;

		char ToLowerAscii(char c) noexcept
		{
			return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
		}

		std::string ToLowerCopy(std::string_view sv)
		{
			std::string out;
			out.reserve(sv.size());
			for (char c : sv) {
				out.push_back(ToLowerAscii(c));
			}
			return out;
		}

		bool IsWordChar(char c) noexcept
		{
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
		}

		bool ContainsSubstr(std::string_view lowerText, std::string_view lowerNeedle) noexcept
		{
			return lowerText.find(lowerNeedle) != std::string_view::npos;
		}

		// Matches a keyword either as a standalone word OR at a camelCase/separator boundary.
		// Example: "lip" matches "LipGloss", "UpperLip", "lip_width", "AZ_LIP_Border",
		// but NOT "clip", "flip", "slip", "ellipse", or "caliper".
		bool ContainsBoundaryKeyword(std::string_view original, std::string_view lowerText, std::string_view lowerKw) noexcept
		{
			if (lowerKw.empty() || lowerText.size() < lowerKw.size()) {
				return false;
			}
			std::size_t pos = 0;
			while ((pos = lowerText.find(lowerKw, pos)) != std::string_view::npos) {
				const std::size_t endPos = pos + lowerKw.size();
				const bool prevSep = (pos == 0) || !IsWordChar(original[pos - 1]);
				const bool nextSep = (endPos == original.size()) || !IsWordChar(original[endPos]);
				const bool prevLowerNextUpper = (pos > 0) &&
				                                (original[pos - 1] >= 'a' && original[pos - 1] <= 'z') &&
				                                (original[pos] >= 'A' && original[pos] <= 'Z');
				const bool curLowerNextUpper = (endPos < original.size()) &&
				                               (original[endPos - 1] >= 'a' && original[endPos - 1] <= 'z') &&
				                               (original[endPos] >= 'A' && original[endPos] <= 'Z');
				const bool curUpperNextUpperLower = (endPos + 1 < original.size()) &&
				                                    (original[endPos - 1] >= 'A' && original[endPos - 1] <= 'Z') &&
				                                    (original[endPos] >= 'A' && original[endPos] <= 'Z') &&
				                                    (original[endPos + 1] >= 'a' && original[endPos + 1] <= 'z');
				const bool leftOk = prevSep || prevLowerNextUpper;
				const bool rightOk = nextSep || curLowerNextUpper || curUpperNextUpperLower;
				if (leftOk && rightOk) {
					return true;
				}
				// Allow common plural suffix 's' at a valid right boundary (e.g. "Ears", "Lips", "Eyes", "Arms").
				if (leftOk && endPos < original.size() && ToLowerAscii(original[endPos]) == 's') {
					const std::size_t afterS = endPos + 1;
					const bool sRightSep = (afterS == original.size()) || !IsWordChar(original[afterS]);
					const bool sNextUpper = (afterS < original.size()) &&
					                        (original[afterS] >= 'A' && original[afterS] <= 'Z');
					if (sRightSep || sNextUpper) {
						return true;
					}
				}
				pos += 1;
			}
			return false;
		}

		bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept
		{
			if (a.size() != b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a.size(); ++i) {
				if (ToLowerAscii(a[i]) != ToLowerAscii(b[i])) {
					return false;
				}
			}
			return true;
		}

		std::string PathToUtf8(const fs::path& p)
		{
			const auto u8 = p.generic_u8string();
			return {reinterpret_cast<const char*>(u8.data()), u8.size()};
		}

		std::string TrimCopy(std::string_view sv)
		{
			std::size_t start = 0;
			while (start < sv.size() && (sv[start] == ' ' || sv[start] == '\t' || sv[start] == '\r' || sv[start] == '\n')) {
				++start;
			}
			std::size_t end = sv.size();
			while (end > start && (sv[end - 1] == ' ' || sv[end - 1] == '\t' || sv[end - 1] == '\r' || sv[end - 1] == '\n')) {
				--end;
			}
			return std::string(sv.substr(start, end - start));
		}

		bool ReadFileBytes(const fs::path& path, std::string& out, std::size_t maxBytes = kMaxPresetBytes)
		{
			std::error_code ec;
			if (!fs::is_regular_file(path, ec)) {
				return false;
			}
			const auto sz = fs::file_size(path, ec);
			if (ec || sz > maxBytes) {
				return false;
			}
			std::ifstream ifs(path, std::ios::binary);
			if (!ifs) {
				return false;
			}
			out.resize(static_cast<std::size_t>(sz));
			if (sz > 0) {
				ifs.read(out.data(), static_cast<std::streamsize>(sz));
				if (!ifs) {
					out.clear();
					return false;
				}
			}
			return true;
		}

		std::string FormatDouble(double value)
		{
			if (!std::isfinite(value)) {
				return "0";
			}
			if (std::fabs(value) == 0.0) {
				return "0";
			}
			char buf[64]{};
			const auto res = std::to_chars(buf, buf + sizeof(buf), value);
			if (res.ec != std::errc{}) {
				return "0";
			}
			return std::string(buf, res.ptr);
		}

		std::string EscapeJsonString(std::string_view input)
		{
			std::string out;
			out.reserve(input.size() + 2);
			out.push_back('"');
			for (unsigned char c : input) {
				switch (c) {
				case '"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\b': out += "\\b"; break;
				case '\f': out += "\\f"; break;
				case '\n': out += "\\n"; break;
				case '\r': out += "\\r"; break;
				case '\t': out += "\\t"; break;
				default:
					if (c < 0x20) {
						static constexpr char kHex[] = "0123456789abcdef";
						out += "\\u00";
						out.push_back(kHex[(c >> 4) & 0x0F]);
						out.push_back(kHex[c & 0x0F]);
					} else {
						out.push_back(static_cast<char>(c));
					}
					break;
				}
			}
			out.push_back('"');
			return out;
		}

		void AppendUtf8Codepoint(std::string& out, std::uint32_t cp)
		{
			if (cp <= 0x7F) {
				out.push_back(static_cast<char>(cp));
			} else if (cp <= 0x7FF) {
				out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
				out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
			} else if (cp <= 0xFFFF) {
				out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
				out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
			} else if (cp <= 0x10FFFF) {
				out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
				out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
			}
		}

		// =========================================================================
		// Pure C++20 STL recursive-descent JSON parser with exact source byte spans
		// =========================================================================
		struct Span
		{
			std::size_t start = 0;
			std::size_t end = 0;
			bool valid = false;
		};

		struct ParsedKeySpan
		{
			std::string key;
			double value = 0.0;
			Span valueSpan{};
		};

		struct ParsedMorphSpan
		{
			std::string name;
			std::vector<ParsedKeySpan> keys;
		};

		struct ParsedPresetData
		{
			bool ok = false;
			bool hasActor = false;
			Span actorObjectSpan{};
			Span actorWeightSpan{};
			Span actorHairColorSpan{};
			bool hasActorWeight = false;
			bool hasActorHairColor = false;
			double weight = 0.0;
			std::uint32_t hairColor = 0;
			std::string headTexture;

			bool hasBodyMorphs = false;
			Span bodyMorphsArraySpan{};
			std::size_t bodyMorphsElementCount = 0;
			std::vector<ParsedMorphSpan> bodyMorphs;

			std::vector<std::string> headParts;
			std::vector<std::string> modNames;
			std::vector<std::string> faceTextures;
			Span rootObjectSpan{};
		};

		class JsonCursor
		{
		public:
			explicit JsonCursor(std::string_view input) noexcept : m_in(input) {}

			void SkipWs() noexcept
			{
				while (m_pos < m_in.size()) {
					const char c = m_in[m_pos];
					if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
						++m_pos;
					} else {
						break;
					}
				}
			}

			bool AtEnd() const noexcept { return m_pos >= m_in.size(); }
			std::size_t Pos() const noexcept { return m_pos; }

			char Peek() const noexcept
			{
				return (m_pos < m_in.size()) ? m_in[m_pos] : '\0';
			}

			bool Consume(char expected) noexcept
			{
				SkipWs();
				if (m_pos < m_in.size() && m_in[m_pos] == expected) {
					++m_pos;
					return true;
				}
				return false;
			}

			bool ParseHex4(std::uint32_t& out) noexcept
			{
				if (m_pos + 4 > m_in.size()) {
					return false;
				}
				std::uint32_t val = 0;
				for (int i = 0; i < 4; ++i) {
					const char c = m_in[m_pos + static_cast<std::size_t>(i)];
					val <<= 4;
					if (c >= '0' && c <= '9') {
						val |= static_cast<std::uint32_t>(c - '0');
					} else if (c >= 'a' && c <= 'f') {
						val |= static_cast<std::uint32_t>(c - 'a' + 10);
					} else if (c >= 'A' && c <= 'F') {
						val |= static_cast<std::uint32_t>(c - 'A' + 10);
					} else {
						return false;
					}
				}
				m_pos += 4;
				out = val;
				return true;
			}

			bool ParseString(std::string& out, Span* span = nullptr)
			{
				SkipWs();
				if (Peek() != '"') {
					return false;
				}
				const std::size_t start = m_pos++;
				out.clear();
				while (m_pos < m_in.size()) {
					const unsigned char c = static_cast<unsigned char>(m_in[m_pos++]);
					if (c == '"') {
						if (span) {
							span->start = start;
							span->end = m_pos;
							span->valid = true;
						}
						return true;
					}
					if (c < 0x20) {
						return false;
					}
					if (c == '\\') {
						if (m_pos >= m_in.size()) {
							return false;
						}
						const char esc = m_in[m_pos++];
						switch (esc) {
						case '"': out.push_back('"'); break;
						case '\\': out.push_back('\\'); break;
						case '/': out.push_back('/'); break;
						case 'b': out.push_back('\b'); break;
						case 'f': out.push_back('\f'); break;
						case 'n': out.push_back('\n'); break;
						case 'r': out.push_back('\r'); break;
						case 't': out.push_back('\t'); break;
						case 'u': {
							std::uint32_t cp = 0;
							if (!ParseHex4(cp)) {
								return false;
							}
							if (cp >= 0xD800 && cp <= 0xDBFF) {
								if (m_pos + 2 <= m_in.size() && m_in[m_pos] == '\\' && m_in[m_pos + 1] == 'u') {
									m_pos += 2;
									std::uint32_t low = 0;
									if (!ParseHex4(low) || low < 0xDC00 || low > 0xDFFF) {
										return false;
									}
									cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
								} else {
									return false;
								}
							} else if (cp >= 0xDC00 && cp <= 0xDFFF) {
								return false;
							}
							AppendUtf8Codepoint(out, cp);
							break;
						}
						default:
							return false;
						}
					} else {
						out.push_back(static_cast<char>(c));
					}
				}
				return false;
			}

			bool ParseNumber(double& out, Span* span = nullptr) noexcept
			{
				SkipWs();
				const std::size_t start = m_pos;
				if (m_pos < m_in.size() && m_in[m_pos] == '-') {
					++m_pos;
				}
				if (m_pos >= m_in.size()) {
					return false;
				}
				if (m_in[m_pos] == '0') {
					++m_pos;
				} else if (m_in[m_pos] >= '1' && m_in[m_pos] <= '9') {
					while (m_pos < m_in.size() && m_in[m_pos] >= '0' && m_in[m_pos] <= '9') {
						++m_pos;
					}
				} else {
					return false;
				}
				if (m_pos < m_in.size() && m_in[m_pos] == '.') {
					++m_pos;
					if (m_pos >= m_in.size() || m_in[m_pos] < '0' || m_in[m_pos] > '9') {
						return false;
					}
					while (m_pos < m_in.size() && m_in[m_pos] >= '0' && m_in[m_pos] <= '9') {
						++m_pos;
					}
				}
				if (m_pos < m_in.size() && (m_in[m_pos] == 'e' || m_in[m_pos] == 'E')) {
					++m_pos;
					if (m_pos < m_in.size() && (m_in[m_pos] == '+' || m_in[m_pos] == '-')) {
						++m_pos;
					}
					if (m_pos >= m_in.size() || m_in[m_pos] < '0' || m_in[m_pos] > '9') {
						return false;
					}
					while (m_pos < m_in.size() && m_in[m_pos] >= '0' && m_in[m_pos] <= '9') {
						++m_pos;
					}
				}
				const std::size_t end = m_pos;
				double val = 0.0;
				const auto res = std::from_chars(m_in.data() + start, m_in.data() + end, val);
				if (res.ec != std::errc{} || res.ptr != m_in.data() + end || !std::isfinite(val)) {
					return false;
				}
				out = val;
				if (span) {
					span->start = start;
					span->end = end;
					span->valid = true;
				}
				return true;
			}

			bool SkipLiteral(std::string_view lit) noexcept
			{
				if (m_in.substr(m_pos, lit.size()) == lit) {
					m_pos += lit.size();
					return true;
				}
				return false;
			}

			bool SkipValue(int depth)
			{
				if (depth > kMaxJsonDepth) {
					return false;
				}
				SkipWs();
				const char c = Peek();
				if (c == '"') {
					std::string tmp;
					return ParseString(tmp);
				}
				if (c == '-' || (c >= '0' && c <= '9')) {
					double tmp = 0.0;
					return ParseNumber(tmp);
				}
				if (c == 't') {
					return SkipLiteral("true");
				}
				if (c == 'f') {
					return SkipLiteral("false");
				}
				if (c == 'n') {
					return SkipLiteral("null");
				}
				if (c == '{') {
					++m_pos;
					SkipWs();
					if (Peek() == '}') {
						++m_pos;
						return true;
					}
					for (;;) {
						std::string key;
						if (!ParseString(key) || !Consume(':') || !SkipValue(depth + 1)) {
							return false;
						}
						SkipWs();
						if (Peek() == ',') {
							++m_pos;
							continue;
						}
						return Consume('}');
					}
				}
				if (c == '[') {
					++m_pos;
					SkipWs();
					if (Peek() == ']') {
						++m_pos;
						return true;
					}
					for (;;) {
						if (!SkipValue(depth + 1)) {
							return false;
						}
						SkipWs();
						if (Peek() == ',') {
							++m_pos;
							continue;
						}
						return Consume(']');
					}
				}
				return false;
			}

		private:
			std::string_view m_in;
			std::size_t m_pos = 0;
		};

		bool ParseActorObject(JsonCursor& cur, ParsedPresetData& data, int depth)
		{
			if (depth > kMaxJsonDepth) {
				return false;
			}
			cur.SkipWs();
			const std::size_t start = cur.Pos();
			if (!cur.Consume('{')) {
				return false;
			}
			data.hasActor = true;
			cur.SkipWs();
			if (cur.Peek() == '}') {
				const std::size_t end = cur.Pos() + 1;
				data.actorObjectSpan = {start, end, true};
				return cur.Consume('}');
			}
			for (;;) {
				std::string key;
				if (!cur.ParseString(key) || !cur.Consume(':')) {
					return false;
				}
				cur.SkipWs();
				if (key == "weight" && (cur.Peek() == '-' || (cur.Peek() >= '0' && cur.Peek() <= '9'))) {
					double v = 0.0;
					Span sp{};
					if (!cur.ParseNumber(v, &sp)) {
						return false;
					}
					data.weight = v;
					data.actorWeightSpan = sp;
					data.hasActorWeight = true;
				} else if (key == "hairColor" && (cur.Peek() == '-' || (cur.Peek() >= '0' && cur.Peek() <= '9'))) {
					double v = 0.0;
					Span sp{};
					if (!cur.ParseNumber(v, &sp)) {
						return false;
					}
					if (v >= 0.0 && v <= static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
						data.hairColor = static_cast<std::uint32_t>(std::llround(v));
					} else if (v < 0.0) {
						data.hairColor = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(v)));
					}
					data.actorHairColorSpan = sp;
					data.hasActorHairColor = true;
				} else if (key == "headTexture" && cur.Peek() == '"') {
					if (!cur.ParseString(data.headTexture)) {
						return false;
					}
				} else {
					if (!cur.SkipValue(depth + 1)) {
						return false;
					}
				}
				cur.SkipWs();
				if (cur.Peek() == ',') {
					cur.Consume(',');
					continue;
				}
				const std::size_t end = cur.Pos() + 1;
				if (!cur.Consume('}')) {
					return false;
				}
				data.actorObjectSpan = {start, end, true};
				return true;
			}
		}

		bool ParseBodyMorphKeysArray(JsonCursor& cur, std::vector<ParsedKeySpan>& keysOut, int depth)
		{
			if (depth > kMaxJsonDepth || !cur.Consume('[')) {
				return false;
			}
			cur.SkipWs();
			if (cur.Peek() == ']') {
				return cur.Consume(']');
			}
			for (;;) {
				cur.SkipWs();
				if (cur.Peek() == '{') {
					if (!cur.Consume('{')) {
						return false;
					}
					ParsedKeySpan entry{};
					cur.SkipWs();
					if (cur.Peek() != '}') {
						for (;;) {
							std::string field;
							if (!cur.ParseString(field) || !cur.Consume(':')) {
								return false;
							}
							cur.SkipWs();
							if (field == "key" && cur.Peek() == '"') {
								if (!cur.ParseString(entry.key)) {
									return false;
								}
							} else if (field == "value" && (cur.Peek() == '-' || (cur.Peek() >= '0' && cur.Peek() <= '9'))) {
								if (!cur.ParseNumber(entry.value, &entry.valueSpan)) {
									return false;
								}
							} else {
								if (!cur.SkipValue(depth + 1)) {
									return false;
								}
							}
							cur.SkipWs();
							if (cur.Peek() == ',') {
								cur.Consume(',');
								continue;
							}
							if (!cur.Consume('}')) {
								return false;
							}
							break;
						}
					} else {
						cur.Consume('}');
					}
					keysOut.push_back(std::move(entry));
				} else {
					if (!cur.SkipValue(depth + 1)) {
						return false;
					}
				}
				cur.SkipWs();
				if (cur.Peek() == ',') {
					cur.Consume(',');
					continue;
				}
				return cur.Consume(']');
			}
		}

		bool ParseBodyMorphsArray(JsonCursor& cur, ParsedPresetData& data, int depth)
		{
			if (depth > kMaxJsonDepth) {
				return false;
			}
			cur.SkipWs();
			const std::size_t start = cur.Pos();
			if (!cur.Consume('[')) {
				return false;
			}
			data.hasBodyMorphs = true;
			cur.SkipWs();
			if (cur.Peek() == ']') {
				const std::size_t end = cur.Pos() + 1;
				data.bodyMorphsArraySpan = {start, end, true};
				return cur.Consume(']');
			}
			for (;;) {
				cur.SkipWs();
				if (cur.Peek() == '{') {
					cur.Consume('{');
					ParsedMorphSpan morph{};
					cur.SkipWs();
					if (cur.Peek() != '}') {
						for (;;) {
							std::string field;
							if (!cur.ParseString(field) || !cur.Consume(':')) {
								return false;
							}
							cur.SkipWs();
							if (field == "name" && cur.Peek() == '"') {
								if (!cur.ParseString(morph.name)) {
									return false;
								}
							} else if (field == "keys" && cur.Peek() == '[') {
								if (!ParseBodyMorphKeysArray(cur, morph.keys, depth + 1)) {
									return false;
								}
							} else {
								if (!cur.SkipValue(depth + 1)) {
									return false;
								}
							}
							cur.SkipWs();
							if (cur.Peek() == ',') {
								cur.Consume(',');
								continue;
							}
							if (!cur.Consume('}')) {
								return false;
							}
							break;
						}
					} else {
						cur.Consume('}');
					}
					++data.bodyMorphsElementCount;
					data.bodyMorphs.push_back(std::move(morph));
				} else {
					if (!cur.SkipValue(depth + 1)) {
						return false;
					}
					++data.bodyMorphsElementCount;
				}
				cur.SkipWs();
				if (cur.Peek() == ',') {
					cur.Consume(',');
					continue;
				}
				const std::size_t end = cur.Pos() + 1;
				if (!cur.Consume(']')) {
					return false;
				}
				data.bodyMorphsArraySpan = {start, end, true};
				return true;
			}
		}

		bool ParseStringOrObjectArrayField(
			JsonCursor& cur,
			std::vector<std::string>& out,
			std::string_view targetField,
			int depth)
		{
			if (depth > kMaxJsonDepth || !cur.Consume('[')) {
				return false;
			}
			cur.SkipWs();
			if (cur.Peek() == ']') {
				return cur.Consume(']');
			}
			for (;;) {
				cur.SkipWs();
				if (cur.Peek() == '"') {
					std::string val;
					if (!cur.ParseString(val)) {
						return false;
					}
					if (!val.empty()) {
						out.push_back(std::move(val));
					}
				} else if (cur.Peek() == '{') {
					cur.Consume('{');
					std::string found;
					cur.SkipWs();
					if (cur.Peek() != '}') {
						for (;;) {
							std::string field;
							if (!cur.ParseString(field) || !cur.Consume(':')) {
								return false;
							}
							cur.SkipWs();
							if (field == targetField && cur.Peek() == '"') {
								if (!cur.ParseString(found)) {
									return false;
								}
							} else {
								if (!cur.SkipValue(depth + 1)) {
									return false;
								}
							}
							cur.SkipWs();
							if (cur.Peek() == ',') {
								cur.Consume(',');
								continue;
							}
							if (!cur.Consume('}')) {
								return false;
							}
							break;
						}
					} else {
						cur.Consume('}');
					}
					if (!found.empty()) {
						out.push_back(std::move(found));
					}
				} else {
					if (!cur.SkipValue(depth + 1)) {
						return false;
					}
				}
				cur.SkipWs();
				if (cur.Peek() == ',') {
					cur.Consume(',');
					continue;
				}
				return cur.Consume(']');
			}
		}

		bool ParseRootPresetJson(std::string_view json, ParsedPresetData& data)
		{
			data = {};
			if (json.size() >= 3 &&
			    static_cast<unsigned char>(json[0]) == 0xEF &&
			    static_cast<unsigned char>(json[1]) == 0xBB &&
			    static_cast<unsigned char>(json[2]) == 0xBF) {
				// Leave BOM intact in rawJson; only parse after BOM.
				json.remove_prefix(3);
				// Note: when patching spans, callers pass offset-adjusted string_view or strip BOM check.
			}
			JsonCursor cur(json);
			cur.SkipWs();
			const std::size_t rootStart = cur.Pos();
			if (!cur.Consume('{')) {
				return false;
			}
			cur.SkipWs();
			if (cur.Peek() == '}') {
				const std::size_t rootEnd = cur.Pos() + 1;
				if (!cur.Consume('}')) {
					return false;
				}
				cur.SkipWs();
				if (!cur.AtEnd()) {
					return false;
				}
				data.rootObjectSpan = {rootStart, rootEnd, true};
				data.ok = true;
				return true;
			}
			for (;;) {
				std::string key;
				if (!cur.ParseString(key) || !cur.Consume(':')) {
					return false;
				}
				cur.SkipWs();
				if (key == "actor" && cur.Peek() == '{') {
					if (!ParseActorObject(cur, data, 1)) {
						return false;
					}
				} else if (key == "bodyMorphs" && cur.Peek() == '[') {
					if (!ParseBodyMorphsArray(cur, data, 1)) {
						return false;
					}
				} else if (key == "headParts" && cur.Peek() == '[') {
					if (!ParseStringOrObjectArrayField(cur, data.headParts, "formIdentifier", 1)) {
						return false;
					}
				} else if (key == "modNames" && cur.Peek() == '[') {
					if (!ParseStringOrObjectArrayField(cur, data.modNames, "name", 1)) {
						return false;
					}
				} else if (key == "faceTextures" && cur.Peek() == '[') {
					if (!ParseStringOrObjectArrayField(cur, data.faceTextures, "texture", 1)) {
						return false;
					}
				} else {
					if (!cur.SkipValue(1)) {
						return false;
					}
				}
				cur.SkipWs();
				if (cur.Peek() == ',') {
					cur.Consume(',');
					continue;
				}
				const std::size_t rootEnd = cur.Pos() + 1;
				if (!cur.Consume('}')) {
					return false;
				}
				cur.SkipWs();
				if (!cur.AtEnd()) {
					return false;
				}
				data.rootObjectSpan = {rootStart, rootEnd, true};
				data.ok = true;
				return true;
			}
		}

		bool HasBodyKeyword(std::string_view original, std::string_view lower, std::string_view kw) noexcept
		{
			return ContainsBoundaryKeyword(original, lower, kw);
		}

		std::string DetectBodyType(const RaceMenuPreset& preset, const ParsedPresetData& data)
		{
			auto containsAny = [&](std::string_view orig, std::string_view kw) {
				return ContainsSubstr(ToLowerCopy(orig), kw);
			};
			auto hasToken = [&](std::string_view orig, std::string_view kw) {
				return ContainsBoundaryKeyword(orig, ToLowerCopy(orig), kw);
			};

			// Check strong identifiers in textures, head parts, and mod names first.
			auto checkSignals = [&](std::string_view text) -> std::string {
				if (hasToken(text, "ube") || containsAny(text, "ube_allrace") || containsAny(text, "!ube")) {
					return "UBE";
				}
				if (containsAny(text, "bhunp")) {
					return "BHUNP";
				}
				if (containsAny(text, "3ba") || containsAny(text, "3bbb") || containsAny(text, "cbbe")) {
					return "3BA/CBBE";
				}
				if (containsAny(text, "himbo")) {
					return "HIMBO";
				}
				return {};
			};

			if (!preset.headTexture.empty()) {
				if (auto t = checkSignals(preset.headTexture); !t.empty()) return t;
			}
			for (const auto& s : data.faceTextures) {
				if (auto t = checkSignals(s); !t.empty()) return t;
			}
			for (const auto& s : preset.headParts) {
				if (auto t = checkSignals(s); !t.empty()) return t;
			}
			for (const auto& s : data.modNames) {
				if (auto t = checkSignals(s); !t.empty()) return t;
			}
			for (const auto& m : preset.bodyMorphs) {
				if (auto t = checkSignals(m.name); !t.empty()) return t;
				for (const auto& k : m.keys) {
					if (auto t = checkSignals(k.key); !t.empty()) return t;
				}
			}
			if (auto t = checkSignals(preset.name); !t.empty()) return t;
			return "Vanilla";
		}

		bool DetectSmpHair(const RaceMenuPreset& preset, const ParsedPresetData& data)
		{
			auto isSmpToken = [](std::string_view s) {
				const std::string low = ToLowerCopy(s);
				return ContainsBoundaryKeyword(s, low, "smp") ||
				       ContainsSubstr(low, "hdt-smp") ||
				       ContainsSubstr(low, "hdtsmp") ||
				       ContainsSubstr(low, "hdt_smp") ||
				       ContainsSubstr(low, "fsmp") ||
				       (ContainsBoundaryKeyword(s, low, "hdt") && ContainsSubstr(low, "hair"));
			};

			for (const auto& s : preset.headParts) {
				if (isSmpToken(s)) {
					return true;
				}
			}
			for (const auto& s : data.modNames) {
				if (isSmpToken(s)) {
					return true;
				}
			}
			for (const auto& m : preset.bodyMorphs) {
				const std::string low = ToLowerCopy(m.name);
				if (low == "hpos_present" && m.PrimaryValue() >= 0.5) {
					return true;
				}
				if (ContainsSubstr(low, "smp") && ContainsSubstr(low, "hair") && m.IsActive()) {
					return true;
				}
			}
			return false;
		}

		void RecomputePresetStats(RaceMenuPreset& preset, const ParsedPresetData& data)
		{
			preset.totalMorphs = preset.bodyMorphs.size();
			preset.activeMorphs = 0;
			preset.totalKeyEntries = 0;
			for (auto& m : preset.bodyMorphs) {
				m.category = CategorizeMorph(m.name);
				preset.totalKeyEntries += m.keys.size();
				if (m.IsActive()) {
					++preset.activeMorphs;
				}
			}
			preset.bodyType = DetectBodyType(preset, data);
			preset.hasSmpHair = DetectSmpHair(preset, data);
			preset.hairTypeLabel = preset.hasSmpHair ? "HDT-SMP" : "Static";
		}

		RaceMenuPreset BuildPresetFromParsed(
			std::string_view json,
			const fs::path& path,
			const ParsedPresetData& data)
		{
			RaceMenuPreset preset{};
			preset.filePath = path;
			preset.name = PathToUtf8(path.stem());
			preset.weight = data.weight;
			preset.hairColor = data.hairColor;
			preset.headTexture = data.headTexture;
			preset.headParts = data.headParts;
			preset.rawJson.assign(json.data(), json.size());

			preset.bodyMorphs.reserve(data.bodyMorphs.size());
			for (const auto& pm : data.bodyMorphs) {
				MorphEntry me{};
				me.name = pm.name;
				me.keys.reserve(pm.keys.size());
				for (const auto& pk : pm.keys) {
					me.keys.push_back(MorphKey{pk.key, pk.value});
				}
				me.category = CategorizeMorph(me.name);
				preset.bodyMorphs.push_back(std::move(me));
			}

			RecomputePresetStats(preset, data);
			return preset;
		}

		std::string SerializeMinimalPreset(const RaceMenuPreset& preset)
		{
			std::string out;
			out += "{\n";
			out += "   \"actor\" : {\n";
			out += "      \"hairColor\" : " + std::to_string(preset.hairColor) + ",\n";
			out += "      \"headTexture\" : " + EscapeJsonString(preset.headTexture) + ",\n";
			out += "      \"weight\" : " + FormatDouble(preset.weight) + "\n";
			out += "   },\n";
			out += "   \"bodyMorphs\" : [";
			if (!preset.bodyMorphs.empty()) {
				out += "\n";
				for (std::size_t i = 0; i < preset.bodyMorphs.size(); ++i) {
					const auto& m = preset.bodyMorphs[i];
					out += "      {\n";
					out += "         \"keys\" : [";
					if (!m.keys.empty()) {
						out += "\n";
						for (std::size_t k = 0; k < m.keys.size(); ++k) {
							out += "            {\n";
							out += "               \"key\" : " + EscapeJsonString(m.keys[k].key) + ",\n";
							out += "               \"value\" : " + FormatDouble(m.keys[k].value) + "\n";
							out += "            }";
							if (k + 1 < m.keys.size()) out += ",";
							out += "\n";
						}
						out += "         ";
					}
					out += "],\n";
					out += "         \"name\" : " + EscapeJsonString(m.name) + "\n";
					out += "      }";
					if (i + 1 < preset.bodyMorphs.size()) out += ",";
					out += "\n";
				}
				out += "   ";
			}
			out += "],\n";
			out += "   \"headParts\" : [";
			if (!preset.headParts.empty()) {
				out += "\n";
				for (std::size_t i = 0; i < preset.headParts.size(); ++i) {
					out += "      " + EscapeJsonString(preset.headParts[i]);
					if (i + 1 < preset.headParts.size()) out += ",";
					out += "\n";
				}
				out += "   ";
			}
			out += "]\n";
			out += "}\n";
			return out;
		}

		struct TextPatch
		{
			std::size_t start = 0;
			std::size_t end = 0;
			std::string replacement;
		};

		bool HasNonEmptyContentBetween(std::string_view sv, std::size_t start, std::size_t end) noexcept
		{
			for (std::size_t i = start; i < end && i < sv.size(); ++i) {
				const char c = sv[i];
				if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
					return true;
				}
			}
			return false;
		}

		std::string DetectNewline(std::string_view sv) noexcept
		{
			return (sv.find("\r\n") != std::string_view::npos) ? "\r\n" : "\n";
		}

		std::string FormatMorphObject(const MorphEntry& m, const std::string& nl)
		{
			std::string out;
			out += "      {" + nl;
			out += "         \"keys\" : [";
			if (!m.keys.empty()) {
				out += nl;
				for (std::size_t k = 0; k < m.keys.size(); ++k) {
					out += "            {" + nl;
					out += "               \"key\" : " + EscapeJsonString(m.keys[k].key) + "," + nl;
					out += "               \"value\" : " + FormatDouble(m.keys[k].value) + nl;
					out += "            }";
					if (k + 1 < m.keys.size()) out += ",";
					out += nl;
				}
				out += "         ";
			}
			out += "]," + nl;
			out += "         \"name\" : " + EscapeJsonString(m.name) + nl;
			out += "      }";
			return out;
		}

		bool BuildPatchedJson(
			const RaceMenuPreset& preset,
			std::string& outJson,
			std::vector<SettingItem>& diffItems,
			std::string& error)
		{
			if (preset.rawJson.empty()) {
				outJson = SerializeMinimalPreset(preset);
				return true;
			}

			std::string_view source = preset.rawJson;
			std::size_t bomOffset = 0;
			if (source.size() >= 3 &&
			    static_cast<unsigned char>(source[0]) == 0xEF &&
			    static_cast<unsigned char>(source[1]) == 0xBB &&
			    static_cast<unsigned char>(source[2]) == 0xBF) {
				bomOffset = 3;
				source.remove_prefix(3);
			}

			ParsedPresetData parsed{};
			if (!ParseRootPresetJson(source, parsed) || !parsed.ok) {
				error = "Preset rawJson is invalid and cannot be patched safely";
				return false;
			}

			const std::string nl = DetectNewline(source);
			std::vector<TextPatch> patches;
			std::string actorInserts;

			// 1. actor.weight
			if (parsed.hasActor) {
				if (parsed.hasActorWeight && parsed.actorWeightSpan.valid) {
					if (std::fabs(preset.weight - parsed.weight) > 1e-12) {
						patches.push_back({
							parsed.actorWeightSpan.start + bomOffset,
							parsed.actorWeightSpan.end + bomOffset,
							FormatDouble(preset.weight)
						});
						SettingItem it{};
						it.section = "actor";
						it.key = "weight";
						it.type = SettingType::String;
						it.origStringVal = FormatDouble(parsed.weight);
						it.stringVal = FormatDouble(preset.weight);
						it.dirty = true;
						diffItems.push_back(std::move(it));
					}
				} else {
					actorInserts += (actorInserts.empty() ? "" : ",") + nl + "      \"weight\" : " + FormatDouble(preset.weight);
					SettingItem it{};
					it.section = "actor";
					it.key = "weight";
					it.type = SettingType::String;
					it.origStringVal = "";
					it.stringVal = FormatDouble(preset.weight);
					it.dirty = true;
					diffItems.push_back(std::move(it));
				}

				// 2. actor.hairColor
				if (parsed.hasActorHairColor && parsed.actorHairColorSpan.valid) {
					if (preset.hairColor != parsed.hairColor) {
						patches.push_back({
							parsed.actorHairColorSpan.start + bomOffset,
							parsed.actorHairColorSpan.end + bomOffset,
							std::to_string(preset.hairColor)
						});
						SettingItem it{};
						it.section = "actor";
						it.key = "hairColor";
						it.type = SettingType::String;
						it.origStringVal = std::to_string(parsed.hairColor);
						it.stringVal = std::to_string(preset.hairColor);
						it.dirty = true;
						diffItems.push_back(std::move(it));
					}
				} else {
					actorInserts += (actorInserts.empty() ? "" : ",") + nl + "      \"hairColor\" : " + std::to_string(preset.hairColor);
					SettingItem it{};
					it.section = "actor";
					it.key = "hairColor";
					it.type = SettingType::String;
					it.origStringVal = "";
					it.stringVal = std::to_string(preset.hairColor);
					it.dirty = true;
					diffItems.push_back(std::move(it));
				}

				if (!actorInserts.empty() && parsed.actorObjectSpan.valid) {
					const std::size_t closeBrace = parsed.actorObjectSpan.end - 1;
					const bool hasMembers = HasNonEmptyContentBetween(source, parsed.actorObjectSpan.start + 1, closeBrace);
					std::string rep = hasMembers ? ("," + actorInserts + nl + "   ") : (actorInserts + nl + "   ");
					patches.push_back({closeBrace + bomOffset, closeBrace + bomOffset, std::move(rep)});
				}
			} else if (parsed.rootObjectSpan.valid) {
				const std::size_t openBrace = parsed.rootObjectSpan.start + 1;
				const bool hasMembers = HasNonEmptyContentBetween(source, openBrace, parsed.rootObjectSpan.end - 1);
				std::string actorBlock = nl + "   \"actor\" : {" + nl +
				                         "      \"hairColor\" : " + std::to_string(preset.hairColor) + "," + nl +
				                         "      \"headTexture\" : " + EscapeJsonString(preset.headTexture) + "," + nl +
				                         "      \"weight\" : " + FormatDouble(preset.weight) + nl +
				                         "   }";
				if (hasMembers) {
					actorBlock += ",";
				}
				patches.push_back({openBrace + bomOffset, openBrace + bomOffset, std::move(actorBlock)});
			}

			// 3. bodyMorphs values (match by name & key occurrence so order changes don't corrupt)
			std::map<std::string, std::vector<std::size_t>> morphLookup;
			for (std::size_t i = 0; i < parsed.bodyMorphs.size(); ++i) {
				morphLookup[parsed.bodyMorphs[i].name].push_back(i);
			}
			std::map<std::string, std::size_t> morphUsedCount;
			std::vector<std::size_t> newMorphIndices;

			for (std::size_t mi = 0; mi < preset.bodyMorphs.size(); ++mi) {
				const auto& edited = preset.bodyMorphs[mi];
				const auto foundIt = morphLookup.find(edited.name);
				const std::size_t occ = morphUsedCount[edited.name]++;
				if (foundIt == morphLookup.end() || occ >= foundIt->second.size()) {
					newMorphIndices.push_back(mi);
					continue;
				}
				const auto& orig = parsed.bodyMorphs[foundIt->second[occ]];
				std::map<std::string, std::vector<std::size_t>> keyLookup;
				for (std::size_t ki = 0; ki < orig.keys.size(); ++ki) {
					keyLookup[orig.keys[ki].key].push_back(ki);
				}
				std::map<std::string, std::size_t> keyUsedCount;
				for (const auto& ek : edited.keys) {
					const auto kIt = keyLookup.find(ek.key);
					const std::size_t kOcc = keyUsedCount[ek.key]++;
					if (kIt == keyLookup.end() || kOcc >= kIt->second.size()) {
						continue;
					}
					const auto& ok = orig.keys[kIt->second[kOcc]];
					if (ok.valueSpan.valid && std::fabs(ek.value - ok.value) > 1e-12) {
						patches.push_back({
							ok.valueSpan.start + bomOffset,
							ok.valueSpan.end + bomOffset,
							FormatDouble(ek.value)
						});
						SettingItem it{};
						it.section = "bodyMorphs";
						it.key = edited.name + ":" + ek.key;
						it.type = SettingType::String;
						it.origStringVal = FormatDouble(ok.value);
						it.stringVal = FormatDouble(ek.value);
						it.dirty = true;
						diffItems.push_back(std::move(it));
					}
				}
			}

			if (!newMorphIndices.empty() && parsed.hasBodyMorphs && parsed.bodyMorphsArraySpan.valid) {
				const std::size_t closeBracket = parsed.bodyMorphsArraySpan.end - 1;
				const bool hasElems = HasNonEmptyContentBetween(source, parsed.bodyMorphsArraySpan.start + 1, closeBracket);
				std::string inserted;
				for (std::size_t n = 0; n < newMorphIndices.size(); ++n) {
					const auto& m = preset.bodyMorphs[newMorphIndices[n]];
					if (hasElems || n > 0) {
						inserted += ",";
					}
					inserted += nl + FormatMorphObject(m, nl);
					SettingItem it{};
					it.section = "bodyMorphs";
					it.key = m.name;
					it.type = SettingType::String;
					it.origStringVal = "";
					it.stringVal = FormatDouble(m.PrimaryValue());
					it.dirty = true;
					diffItems.push_back(std::move(it));
				}
				inserted += nl + "   ";
				patches.push_back({closeBracket + bomOffset, closeBracket + bomOffset, std::move(inserted)});
			}

			// Sort right-to-left so earlier byte offsets stay valid while splicing.
			std::sort(patches.begin(), patches.end(), [](const TextPatch& a, const TextPatch& b) {
				return a.start > b.start;
			});

			outJson = preset.rawJson;
			for (const auto& p : patches) {
				if (p.start > p.end || p.end > outJson.size()) {
					error = "Internal JSON patch range error";
					return false;
				}
				outJson.replace(p.start, p.end - p.start, p.replacement);
			}

			// Verify patched JSON still parses cleanly before returning.
			ParsedPresetData verify{};
			if (!ParseRootPresetJson(outJson, verify) || !verify.ok) {
				error = "Patched JSON failed validation; aborting write";
				return false;
			}
			return true;
		}

		// =========================================================================
		// Minimal line-preserving INI helper for skee64.ini and NOGGIN.ini
		// =========================================================================
		struct IniEntry
		{
			std::string section;
			std::string key;
			std::string value;
			std::size_t lineIndex = 0;
		};

		struct IniDoc
		{
			std::vector<std::string> lines;
			std::string newline = "\r\n";
			bool trailingNewline = true;
			std::vector<IniEntry> entries;

			void Parse(std::string_view text)
			{
				lines.clear();
				entries.clear();
				newline = (text.find("\r\n") != std::string_view::npos) ? "\r\n" : "\n";
				trailingNewline = !text.empty() && (text.back() == '\n' || text.back() == '\r');

				std::size_t pos = 0;
				std::string currentSection;
				while (pos <= text.size()) {
					const std::size_t lf = text.find('\n', pos);
					std::string_view line = (lf == std::string_view::npos)
						? text.substr(pos)
						: text.substr(pos, lf - pos);
					if (!line.empty() && line.back() == '\r') {
						line.remove_suffix(1);
					}
					if (lf == std::string_view::npos && line.empty() && pos == text.size()) {
						break;
					}
					const std::size_t idx = lines.size();
					lines.emplace_back(line);

					const std::string trimmed = TrimCopy(line);
					if (!trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
						if (trimmed.front() == '[' && trimmed.back() == ']') {
							currentSection = TrimCopy(std::string_view(trimmed).substr(1, trimmed.size() - 2));
						} else {
							const std::size_t eq = line.find('=');
							if (eq != std::string_view::npos) {
								std::string k = TrimCopy(line.substr(0, eq));
								std::string vRaw = TrimCopy(line.substr(eq + 1));
								// Strip inline comment starting with ';'
								const std::size_t semi = vRaw.find(';');
								if (semi != std::string::npos) {
									vRaw = TrimCopy(std::string_view(vRaw).substr(0, semi));
								}
								if (!k.empty()) {
									entries.push_back({currentSection, std::move(k), std::move(vRaw), idx});
								}
							}
						}
					}

					if (lf == std::string_view::npos) {
						break;
					}
					pos = lf + 1;
				}
			}

			std::vector<std::size_t> FindKeyIndices(std::string_view key) const
			{
				std::vector<std::size_t> out;
				for (std::size_t i = 0; i < entries.size(); ++i) {
					if (EqualsIgnoreCase(entries[i].key, key)) {
						out.push_back(i);
					}
				}
				return out;
			}

			std::optional<std::string> GetFirstValue(std::string_view key) const
			{
				for (const auto& e : entries) {
					if (EqualsIgnoreCase(e.key, key)) {
						return e.value;
					}
				}
				return std::nullopt;
			}

			void SetLineValue(std::size_t entryIdx, std::string_view newVal)
			{
				auto& entry = entries[entryIdx];
				auto& line = lines[entry.lineIndex];
				const std::size_t eq = line.find('=');
				if (eq == std::string::npos) {
					return;
				}
				// Preserve inline comment if present.
				const std::size_t semi = line.find(';', eq + 1);
				std::string comment;
				if (semi != std::string::npos) {
					comment = " " + line.substr(semi);
				}
				line = line.substr(0, eq + 1) + " " + std::string(newVal) + comment;
				entry.value = std::string(newVal);
			}

			void UpsertInSection(std::string_view section, std::string_view key, std::string_view newVal)
			{
				// Find exact section header if present.
				std::size_t insertAfterLine = lines.size();
				bool foundSection = false;
				std::string currentSection;
				for (std::size_t i = 0; i < lines.size(); ++i) {
					const std::string trimmed = TrimCopy(lines[i]);
					if (!trimmed.empty() && trimmed.front() == '[' && trimmed.back() == ']') {
						if (foundSection) {
							insertAfterLine = i;
							break;
						}
						currentSection = TrimCopy(std::string_view(trimmed).substr(1, trimmed.size() - 2));
						if (EqualsIgnoreCase(currentSection, section)) {
							foundSection = true;
							insertAfterLine = i + 1;
						}
					} else if (foundSection && !trimmed.empty()) {
						insertAfterLine = i + 1;
					}
				}

				const std::string newLine = std::string(key) + " = " + std::string(newVal);
				if (foundSection) {
					lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insertAfterLine), newLine);
					for (auto& e : entries) {
						if (e.lineIndex >= insertAfterLine) {
							++e.lineIndex;
						}
					}
					entries.push_back({std::string(section), std::string(key), std::string(newVal), insertAfterLine});
				} else {
					if (!lines.empty() && !TrimCopy(lines.back()).empty()) {
						lines.emplace_back();
					}
					lines.push_back("[" + std::string(section) + "]");
					const std::size_t valLine = lines.size();
					lines.push_back(newLine);
					entries.push_back({std::string(section), std::string(key), std::string(newVal), valLine});
				}
			}

			std::string Dump() const
			{
				std::string out;
				for (std::size_t i = 0; i < lines.size(); ++i) {
					out += lines[i];
					if (i + 1 < lines.size() || trailingNewline) {
						out += newline;
					}
				}
				if (!trailingNewline && !out.empty()) {
					out += newline;
				}
				return out;
			}
		};

		bool ParseIntStrict(std::string_view sv, int& out) noexcept
		{
			const std::string trimmed = TrimCopy(sv);
			if (trimmed.empty()) {
				return false;
			}
			const auto res = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), out);
			return res.ec == std::errc{} && res.ptr == trimmed.data() + trimmed.size();
		}

		bool IsEnabledBool(std::string_view sv) noexcept
		{
			const std::string low = ToLowerCopy(TrimCopy(sv));
			return low == "1" || low == "true" || low == "yes";
		}

		struct SkeeSpec
		{
			const char* section;
			const char* key;
			int minOrExact;
			bool isAtLeast;
			const char* recommendedStr;
			const char* reason;
		};

		constexpr std::array<SkeeSpec, 5> kSkeeSpecs{{
			{"Display", "uTintMaskResolution", 2048, true, "2048", "Crisp 2K+ tint masks prevent blurry makeup, blush, and warpaint."},
			{"Features", "bEnableFaceOverlays", 1, false, "1", "Enables RaceMenu face overlays for makeup, scars, and freckles."},
			{"Overlays", "bEnableBodyOverlays", 1, false, "1", "Enables RaceMenu body overlays for tattoos, sheen, and skin details."},
			{"Overlays", "iNumOverlays", 12, true, "12", "Raises overlay slot cap to 12+ so layered presets do not truncate."},
			{"General", "bEnableCameraControl", 1, false, "1", "Enables free RaceMenu camera rotation and zoom controls."},
		}};

		struct NogginSpec
		{
			const char* key;
			const char* recommendedStr;
			const char* reason;
		};

		constexpr std::array<NogginSpec, 4> kNogginSpecs{{
			{"bEnabled", "0", "NOGGIN hides the player head mesh and conflicts with RaceMenu & SMP hair presets."},
			{"bRestoreOnLoad", "0", "Restoring hidden head state on save load can keep the player head invisible in RaceMenu."},
			{"bKeepHeadHiddenInMenus", "0", "Keeping the head hidden in menus causes invisible heads inside RaceMenu and character previews."},
			{"bLockTweenMenuCamera", "0", "Locking the tween menu camera interferes with RaceMenu camera framing and presets."},
		}};

		bool IsHexDigitAscii(char c) noexcept
		{
			return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
		}

		bool IsPrefixSep(char c) noexcept
		{
			return c == '_' || c == '-' || c == ' ' || c == '\t' || c == ':';
		}

		bool EndsWithIgnoreCase(std::string_view sv, std::string_view suffix) noexcept
		{
			if (sv.size() < suffix.size()) {
				return false;
			}
			return EqualsIgnoreCase(sv.substr(sv.size() - suffix.size()), suffix);
		}

		bool IsSmpHeadPartName(std::string_view raw)
		{
			const std::string low = ToLowerCopy(raw);
			return ContainsBoundaryKeyword(raw, low, "smp") ||
			       ContainsBoundaryKeyword(raw, low, "hdt") ||
			       ContainsSubstr(low, "hdt-smp") ||
			       ContainsSubstr(low, "hdtsmp") ||
			       ContainsSubstr(low, "hdt_smp") ||
			       ContainsSubstr(low, "ks-smp") ||
			       ContainsSubstr(low, "kssmp") ||
			       ContainsSubstr(low, "ks_smp") ||
			       ContainsSubstr(low, "fsmp") ||
			       ContainsSubstr(low, "physics");
		}

		std::string ClassifyHeadPartKind(std::string_view raw)
		{
			const std::string low = ToLowerCopy(raw);
			if (ContainsSubstr(low, "brow") || ContainsSubstr(low, "eyebrow")) {
				return "Brows";
			}
			if (ContainsSubstr(low, "eye") || ContainsSubstr(low, "lash") ||
			    ContainsBoundaryKeyword(raw, low, "iris") ||
			    ContainsSubstr(low, "pupil") || ContainsSubstr(low, "sclera")) {
				return "Eyes";
			}
			if (ContainsSubstr(low, "hair") || ContainsBoundaryKeyword(raw, low, "wig") ||
			    ContainsSubstr(low, "pony") || ContainsSubstr(low, "braid") ||
			    ContainsSubstr(low, "bangs") || ContainsSubstr(low, "fringe") ||
			    ContainsSubstr(low, "tress") || ContainsSubstr(low, "beard") ||
			    ContainsSubstr(low, "scalp") || ContainsSubstr(low, "locks") ||
			    ContainsSubstr(low, "kshair") || ContainsSubstr(low, "hairline") ||
			    ContainsSubstr(low, "hairdo")) {
				return "Hair";
			}
			if (ContainsSubstr(low, "mouth") || ContainsSubstr(low, "teeth") ||
			    ContainsSubstr(low, "tooth") || ContainsSubstr(low, "tongue") ||
			    ContainsSubstr(low, "fang") ||
			    ContainsBoundaryKeyword(raw, low, "lip") ||
			    ContainsBoundaryKeyword(raw, low, "jaw")) {
				return "Mouth";
			}
			if (ContainsSubstr(low, "head") || ContainsSubstr(low, "face") ||
			    ContainsSubstr(low, "skull") || ContainsSubstr(low, "highpoly") ||
			    ContainsSubstr(low, "hphead") ||
			    ContainsBoundaryKeyword(raw, low, "ube") ||
			    ContainsBoundaryKeyword(raw, low, "scar")) {
				return "Head";
			}
			return "Other";
		}

		std::string CleanHeadPartDisplayName(std::string_view raw)
		{
			std::string work = TrimCopy(raw);
			// Strip trailing plugin form ID suffix (e.g. "Tullius Hair 3 SMP.esp|338A5B")
			const std::size_t pipePos = work.find('|');
			if (pipePos != std::string::npos) {
				work = TrimCopy(std::string_view(work).substr(0, pipePos));
				if (EndsWithIgnoreCase(work, ".esp") ||
				    EndsWithIgnoreCase(work, ".esm") ||
				    EndsWithIgnoreCase(work, ".esl")) {
					work.erase(work.size() - 4);
				}
			}

			// Strip leading hex/numeric prefixes followed by a separator (e.g. "0x001A_", "000123_", "12345 - ")
			std::string_view sv(work);
			bool stripped = true;
			while (stripped && !sv.empty()) {
				stripped = false;
				if (sv.size() > 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
					std::size_t i = 2;
					while (i < sv.size() && IsHexDigitAscii(sv[i])) {
						++i;
					}
					if (i > 2 && i < sv.size() && IsPrefixSep(sv[i])) {
						while (i < sv.size() && IsPrefixSep(sv[i])) {
							++i;
						}
						sv.remove_prefix(i);
						stripped = true;
						continue;
					}
				}
				std::size_t i = 0;
				bool hasDigit = false;
				bool allDigits = true;
				while (i < sv.size() && IsHexDigitAscii(sv[i])) {
					if (sv[i] >= '0' && sv[i] <= '9') {
						hasDigit = true;
					} else {
						allDigits = false;
					}
					++i;
				}
				const bool isPrefix = (allDigits && i >= 1) || (hasDigit && i >= 4);
				if (isPrefix && i < sv.size() && IsPrefixSep(sv[i])) {
					while (i < sv.size() && IsPrefixSep(sv[i])) {
						++i;
					}
					sv.remove_prefix(i);
					stripped = true;
				}
			}

			// Replace underscores with spaces and collapse repeated whitespace
			std::string out;
			out.reserve(sv.size());
			bool lastSpace = false;
			for (char c : sv) {
				if (c == '_' || c == ' ' || c == '\t') {
					if (!out.empty() && !lastSpace) {
						out.push_back(' ');
						lastSpace = true;
					}
				} else {
					out.push_back(c);
					lastSpace = false;
				}
			}
			out = TrimCopy(out);
			if (out.empty()) {
				return TrimCopy(raw);
			}
			return out;
		}
	}  // namespace

	const char* MorphCategoryLabel(MorphCategory category, bool german) noexcept
	{
		switch (category) {
		case MorphCategory::Body: return german ? "Körper" : "Body";
		case MorphCategory::Face: return german ? "Gesicht" : "Face";
		case MorphCategory::HairSMP: return german ? "Haare & SMP" : "Hair & SMP";
		case MorphCategory::EyesBrows: return german ? "Augen & Brauen" : "Eyes & Brows";
		case MorphCategory::MakeupOverlays: return german ? "Makeup & Overlays" : "Makeup & Overlays";
		case MorphCategory::Other: return german ? "Sonstige" : "Other";
		}
		return german ? "Sonstige" : "Other";
	}

	double MorphEntry::PrimaryValue() const noexcept
	{
		if (keys.empty()) {
			return 0.0;
		}
		double best = keys.front().value;
		double bestAbs = std::fabs(best);
		for (std::size_t i = 1; i < keys.size(); ++i) {
			const double curAbs = std::fabs(keys[i].value);
			if (curAbs > bestAbs) {
				best = keys[i].value;
				bestAbs = curAbs;
			}
		}
		return best;
	}

	bool MorphEntry::IsActive(double eps) const noexcept
	{
		for (const auto& k : keys) {
			if (std::fabs(k.value) > eps) {
				return true;
			}
		}
		return false;
	}

	MorphCategory CategorizeMorph(std::string_view name) noexcept
	{
		if (name.empty()) {
			return MorphCategory::Other;
		}
		// Copy into a small stack/heap lowercase buffer for fast matching.
		std::string low;
		low.reserve(name.size());
		for (char c : name) {
			low.push_back(ToLowerAscii(c));
		}

		// 1. Hair & SMP
		if (ContainsSubstr(low, "hpos_") || ContainsSubstr(low, "hpos ") ||
		    ContainsSubstr(low, "hair") || ContainsSubstr(low, "pony") ||
		    ContainsSubstr(low, "braid") || ContainsSubstr(low, "bangs") ||
		    ContainsSubstr(low, "fringe") || ContainsSubstr(low, "tress") ||
		    ContainsSubstr(low, "ahoge") || ContainsSubstr(low, "bdor") ||
		    ContainsSubstr(low, "scalp") || ContainsSubstr(low, "strand") ||
		    ContainsBoundaryKeyword(name, low, "smp") ||
		    ContainsBoundaryKeyword(name, low, "wig")) {
			return MorphCategory::HairSMP;
		}

		// 2. Makeup & Overlays (checked before EyesBrows so eyeliner/eyeshadow land here)
		if (ContainsSubstr(low, "tint") || ContainsSubstr(low, "makeup") ||
		    ContainsSubstr(low, "overlay") || ContainsSubstr(low, "blush") ||
		    ContainsSubstr(low, "tattoo") || ContainsSubstr(low, "warpaint") ||
		    ContainsSubstr(low, "eyeliner") || ContainsSubstr(low, "eyeshadow") ||
		    ContainsSubstr(low, "lipstick") || ContainsSubstr(low, "lipgloss") ||
		    ContainsSubstr(low, "freckle") || ContainsSubstr(low, "mascara") ||
		    ContainsSubstr(low, "cosmetic") || ContainsSubstr(low, "rouge") ||
		    ContainsSubstr(low, "sunburn") || ContainsSubstr(low, "gloss") ||
		    ContainsBoundaryKeyword(name, low, "lip") ||
		    ContainsBoundaryKeyword(name, low, "mole") ||
		    ContainsBoundaryKeyword(name, low, "scar") ||
		    ContainsBoundaryKeyword(name, low, "dirt") ||
		    ContainsBoundaryKeyword(name, low, "paint") ||
		    ContainsBoundaryKeyword(name, low, "tan")) {
			return MorphCategory::MakeupOverlays;
		}

		// 3. Eyes & Brows
		if (ContainsSubstr(low, "eyebrow") || ContainsSubstr(low, "eyelash") ||
		    ContainsSubstr(low, "eyelid") || ContainsSubstr(low, "pupil") ||
		    ContainsSubstr(low, "sclera") || ContainsSubstr(low, "canthus") ||
		    ContainsSubstr(low, "cornea") || ContainsSubstr(low, "brow") ||
		    ContainsSubstr(low, "lash") ||
		    ContainsBoundaryKeyword(name, low, "eye") ||
		    ContainsBoundaryKeyword(name, low, "iris") ||
		    ContainsBoundaryKeyword(name, low, "gaze")) {
			return MorphCategory::EyesBrows;
		}

		// 4. Body (checked before Face so ForearmSize/SacralDimples land in Body)
		if (ContainsSubstr(low, "breast") || ContainsSubstr(low, "boob") ||
		    ContainsSubstr(low, "bust") || ContainsSubstr(low, "cleavage") ||
		    ContainsSubstr(low, "nipple") || ContainsSubstr(low, "areola") ||
		    ContainsSubstr(low, "belly") || ContainsSubstr(low, "navel") ||
		    ContainsSubstr(low, "waist") || ContainsSubstr(low, "abdomen") ||
		    ContainsSubstr(low, "pelvis") || ContainsSubstr(low, "glute") ||
		    ContainsSubstr(low, "butt") || ContainsSubstr(low, "anus") ||
		    ContainsSubstr(low, "pubic") || ContainsSubstr(low, "crotch") ||
		    ContainsSubstr(low, "labia") || ContainsSubstr(low, "groin") ||
		    ContainsSubstr(low, "vulva") || ContainsSubstr(low, "thigh") ||
		    ContainsSubstr(low, "calv") || ContainsSubstr(low, "calf") ||
		    ContainsSubstr(low, "knee") || ContainsSubstr(low, "ankle") ||
		    ContainsSubstr(low, "feet") || ContainsSubstr(low, "foot") ||
		    ContainsSubstr(low, "shoulder") || ContainsSubstr(low, "tricep") ||
		    ContainsSubstr(low, "bicep") || ContainsSubstr(low, "forearm") ||
		    ContainsSubstr(low, "wrist") || ContainsSubstr(low, "finger") ||
		    ContainsSubstr(low, "torso") || ContainsSubstr(low, "sternum") ||
		    ContainsSubstr(low, "clavicle") || ContainsSubstr(low, "collar") ||
		    ContainsSubstr(low, "scapula") || ContainsSubstr(low, "trapezius") ||
		    ContainsSubstr(low, "spine") || ContainsSubstr(low, "sacral") ||
		    ContainsSubstr(low, "muscl") || ContainsSubstr(low, "skinny") ||
		    ContainsSubstr(low, "chubby") || ContainsSubstr(low, "curvy") ||
		    ContainsSubstr(low, "flank") || ContainsSubstr(low, "oblique") ||
		    ContainsSubstr(low, "chest") || ContainsSubstr(low, "tummy") ||
		    ContainsSubstr(low, "hamstring") || ContainsSubstr(low, "pushup") ||
		    ContainsSubstr(low, "perky") || ContainsSubstr(low, "saggy") ||
		    ContainsSubstr(low, "cbbe") || ContainsSubstr(low, "bhunp") ||
		    ContainsSubstr(low, "himbo") || ContainsSubstr(low, "bodyslide") ||
		    ContainsSubstr(low, "3ba") || ContainsSubstr(low, "3bbb") ||
		    ContainsSubstr(low, "hipbone") || ContainsSubstr(low, "hips") ||
		    ContainsSubstr(low, "backvalley") || ContainsSubstr(low, "backdepth") ||
		    ContainsSubstr(low, "venus") || ContainsSubstr(low, "donaught") ||
		    HasBodyKeyword(name, low, "ube") || HasBodyKeyword(name, low, "hip") ||
		    HasBodyKeyword(name, low, "arm") || HasBodyKeyword(name, low, "leg") ||
		    HasBodyKeyword(name, low, "abs") || HasBodyKeyword(name, low, "rib") ||
		    HasBodyKeyword(name, low, "back") || HasBodyKeyword(name, low, "hand") ||
		    HasBodyKeyword(name, low, "toe") || HasBodyKeyword(name, low, "heel") ||
		    HasBodyKeyword(name, low, "shin") || HasBodyKeyword(name, low, "quad") ||
		    HasBodyKeyword(name, low, "lat") || HasBodyKeyword(name, low, "vag") ||
		    HasBodyKeyword(name, low, "clit") || HasBodyKeyword(name, low, "nip") ||
		    HasBodyKeyword(name, low, "fat") || HasBodyKeyword(name, low, "slim")) {
			return MorphCategory::Body;
		}

		// 5. Face
		if (ContainsSubstr(low, "face") || ContainsSubstr(low, "nose") ||
		    ContainsSubstr(low, "nostril") || ContainsSubstr(low, "nasal") ||
		    ContainsSubstr(low, "chin") || ContainsSubstr(low, "cheek") ||
		    ContainsSubstr(low, "forehead") || ContainsSubstr(low, "temple") ||
		    ContainsSubstr(low, "neck") || ContainsSubstr(low, "mouth") ||
		    ContainsSubstr(low, "head") || ContainsSubstr(low, "skull") ||
		    ContainsSubstr(low, "philtrum") || ContainsSubstr(low, "dimple") ||
		    ContainsSubstr(low, "frown") || ContainsSubstr(low, "smile") ||
		    ContainsBoundaryKeyword(name, low, "jaw") ||
		    ContainsBoundaryKeyword(name, low, "ear")) {
			return MorphCategory::Face;
		}

		return MorphCategory::Other;
	}

	RaceMenuPreset ParsePresetJson(std::string_view json, const fs::path& path)
	{
		std::string_view parseView = json;
		if (parseView.size() >= 3 &&
		    static_cast<unsigned char>(parseView[0]) == 0xEF &&
		    static_cast<unsigned char>(parseView[1]) == 0xBB &&
		    static_cast<unsigned char>(parseView[2]) == 0xBF) {
			parseView.remove_prefix(3);
		}
		ParsedPresetData data{};
		if (!ParseRootPresetJson(parseView, data) || !data.ok) {
			RaceMenuPreset empty{};
			empty.filePath = path;
			empty.name = PathToUtf8(path.stem());
			return empty;
		}
		return BuildPresetFromParsed(json, path, data);
	}

	std::vector<RaceMenuPreset> ScanRaceMenuPresets(const fs::path& dataDir)
	{
		std::vector<RaceMenuPreset> results;
		if (dataDir.empty()) {
			return results;
		}
		const fs::path presetsDir = dataDir / "SKSE" / "Plugins" / "CharGen" / "Presets";
		std::error_code ec;
		if (!fs::is_directory(presetsDir, ec)) {
			return results;
		}

		std::vector<fs::path> jslotFiles;
		for (const auto& entry : fs::directory_iterator(presetsDir, fs::directory_options::skip_permission_denied, ec)) {
			if (ec) {
				break;
			}
			std::error_code entryEc;
			if (!entry.is_regular_file(entryEc) || entryEc) {
				continue;
			}
			const auto ext = ToLowerCopy(PathToUtf8(entry.path().extension()));
			if (ext == ".jslot") {
				jslotFiles.push_back(entry.path());
			}
		}

		std::sort(jslotFiles.begin(), jslotFiles.end(), [](const fs::path& a, const fs::path& b) {
			return ToLowerCopy(PathToUtf8(a.filename())) < ToLowerCopy(PathToUtf8(b.filename()));
		});

		for (const auto& file : jslotFiles) {
			std::string bytes;
			if (!ReadFileBytes(file, bytes)) {
				continue;
			}
			std::string_view parseView = bytes;
			if (parseView.size() >= 3 &&
			    static_cast<unsigned char>(parseView[0]) == 0xEF &&
			    static_cast<unsigned char>(parseView[1]) == 0xBB &&
			    static_cast<unsigned char>(parseView[2]) == 0xBF) {
				parseView.remove_prefix(3);
			}
			ParsedPresetData data{};
			if (!ParseRootPresetJson(parseView, data) || !data.ok) {
				continue;
			}
			results.push_back(BuildPresetFromParsed(bytes, file, data));
		}
		return results;
	}

	std::vector<std::size_t> FilterMorphs(
		const RaceMenuPreset& preset,
		int categoryFilter,
		bool activeOnly,
		std::string_view search)
	{
		std::vector<std::size_t> indices;
		indices.reserve(preset.bodyMorphs.size());
		const std::string lowSearch = ToLowerCopy(search);

		for (std::size_t i = 0; i < preset.bodyMorphs.size(); ++i) {
			const auto& m = preset.bodyMorphs[i];
			if (categoryFilter >= 0 && static_cast<int>(m.category) != categoryFilter) {
				continue;
			}
			if (activeOnly && !m.IsActive()) {
				continue;
			}
			if (!lowSearch.empty()) {
				bool matched = ContainsSubstr(ToLowerCopy(m.name), lowSearch);
				if (!matched) {
					for (const auto& k : m.keys) {
						if (ContainsSubstr(ToLowerCopy(k.key), lowSearch)) {
							matched = true;
							break;
						}
					}
				}
				if (!matched) {
					continue;
				}
			}
			indices.push_back(i);
		}
		return indices;
	}

	bool SavePresetAtomic(
		const RaceMenuPreset& preset,
		const fs::path& outPath,
		std::string& error)
	{
		error.clear();
		if (outPath.empty()) {
			error = "Output path is empty";
			return false;
		}

		std::string outputBytes;
		std::vector<SettingItem> diffItems;
		if (!BuildPatchedJson(preset, outputBytes, diffItems, error)) {
			return false;
		}

		std::error_code ec;
		if (fs::exists(outPath, ec) && !ec) {
			// Record a TimeMachine snapshot before overwriting an existing preset.
			ModEntry backupMod{};
			backupMod.id = "racemenu:" + PathToUtf8(outPath.filename());
			backupMod.displayName = preset.name.empty() ? PathToUtf8(outPath.stem()) : preset.name;
			backupMod.source = ModSourceType::SkseJson;
			backupMod.configPath = outPath;
			SettingSection sec{};
			sec.name = "RaceMenuPreset";
			sec.items = diffItems;
			if (!sec.items.empty()) {
				backupMod.sections.push_back(std::move(sec));
				if (!CaptureSnapshot(std::span<const ModEntry>(&backupMod, 1), "racemenu_preset_save")) {
					error = "Failed to capture TimeMachine snapshot";
					return false;
				}
			}
		}

		if (!WriteFileAtomic(outPath, outputBytes)) {
			error = "Failed to write preset file atomically";
			return false;
		}
		return true;
	}

	RaceMenuHealthReport AnalyzeRaceMenuSetup(const fs::path& dataDir)
	{
		RaceMenuHealthReport report{};
		const fs::path pluginsDir = dataDir / "SKSE" / "Plugins";
		report.skeeIniPath = pluginsDir / "skee64.ini";
		report.nogginIniPath = pluginsDir / "NOGGIN.ini";

		std::string skeeBytes;
		IniDoc skeeDoc{};
		if (ReadFileBytes(report.skeeIniPath, skeeBytes, 4u * 1024u * 1024u)) {
			report.skeeFound = true;
			skeeDoc.Parse(skeeBytes);
		}

		for (const auto& spec : kSkeeSpecs) {
			RaceMenuHealthItem item{};
			item.key = spec.key;
			item.recommended = spec.recommendedStr;
			item.reason = spec.reason;

			const auto matches = skeeDoc.FindKeyIndices(spec.key);
			if (matches.empty()) {
				item.current = report.skeeFound ? "<missing>" : "<skee64.ini missing>";
				item.ok = false;
			} else {
				// Evaluate all occurrences (e.g. Face & Body iNumOverlays) and report the weakest.
				bool allOk = true;
				int worstVal = 0;
				std::string worstStr;
				for (std::size_t idx : matches) {
					const auto& valStr = skeeDoc.entries[idx].value;
					int parsed = 0;
					const bool isNum = ParseIntStrict(valStr, parsed);
					bool okHere = false;
					if (spec.isAtLeast) {
						okHere = isNum && parsed >= spec.minOrExact;
					} else {
						okHere = (isNum && parsed == spec.minOrExact) ||
						         (spec.minOrExact == 1 && IsEnabledBool(valStr));
					}
					if (!okHere) {
						if (allOk || (isNum && parsed < worstVal)) {
							worstVal = parsed;
							worstStr = valStr;
						}
						allOk = false;
					} else if (allOk && worstStr.empty()) {
						worstStr = valStr;
					}
				}
				item.current = worstStr.empty() ? skeeDoc.entries[matches.front()].value : worstStr;
				item.ok = allOk;
			}

			if (!item.ok) {
				++report.pendingFixes;
			}
			report.items.push_back(std::move(item));
		}

		std::string nogginBytes;
		if (ReadFileBytes(report.nogginIniPath, nogginBytes, 1024u * 1024u)) {
			IniDoc nogginDoc{};
			nogginDoc.Parse(nogginBytes);
			for (const auto& spec : kNogginSpecs) {
				const auto matches = nogginDoc.FindKeyIndices(spec.key);
				if (matches.empty()) {
					continue;
				}
				std::string effectiveVal = TrimCopy(nogginDoc.entries[matches.front()].value);
				bool allZero = true;
				for (std::size_t idx : matches) {
					const std::string cur = TrimCopy(nogginDoc.entries[idx].value);
					if (cur != "0") {
						if (allZero) {
							effectiveVal = cur;
						}
						allZero = false;
					}
				}
				RaceMenuHealthItem item{};
				item.key = std::string("NOGGIN:") + spec.key;
				item.current = effectiveVal;
				item.recommended = spec.recommendedStr;
				item.reason = spec.reason;
				item.ok = allZero;
				if (!item.ok) {
					report.nogginConflict = true;
					++report.pendingFixes;
				}
				report.items.push_back(std::move(item));
			}
		}

		return report;
	}

	bool ApplyNextGenRaceMenuPreset(const fs::path& dataDir, std::string& summary)
	{
		summary.clear();
		if (dataDir.empty()) {
			summary = "Data directory is empty.";
			return false;
		}
		const fs::path pluginsDir = dataDir / "SKSE" / "Plugins";
		const fs::path skeePath = pluginsDir / "skee64.ini";
		const fs::path nogginPath = pluginsDir / "NOGGIN.ini";

		std::error_code ec;
		const bool pluginsDirExists = fs::is_directory(pluginsDir, ec) && !ec;
		const bool skeeExists = fs::is_regular_file(skeePath, ec) && !ec;
		const bool nogginExists = fs::is_regular_file(nogginPath, ec) && !ec;

		int skeeChanges = 0;
		int nogginChanges = 0;
		std::vector<ModEntry> snapshotMods;

		// 1. Update or create skee64.ini when skee64.ini exists or Plugins dir exists.
		if (skeeExists || pluginsDirExists) {
			std::string skeeBytes;
			IniDoc skeeDoc{};
			if (skeeExists && ReadFileBytes(skeePath, skeeBytes, 4u * 1024u * 1024u)) {
				skeeDoc.Parse(skeeBytes);
			}

			SettingSection diffSec{};
			diffSec.name = "skee64.ini";

			for (const auto& spec : kSkeeSpecs) {
				const auto matches = skeeDoc.FindKeyIndices(spec.key);
				if (matches.empty()) {
					skeeDoc.UpsertInSection(spec.section, spec.key, spec.recommendedStr);
					++skeeChanges;
					SettingItem it{};
					it.section = spec.section;
					it.key = spec.key;
					it.type = SettingType::String;
					it.origStringVal = "";
					it.stringVal = spec.recommendedStr;
					it.dirty = true;
					diffSec.items.push_back(std::move(it));
				} else {
					for (std::size_t idx : matches) {
						const std::string before = skeeDoc.entries[idx].value;
						int parsed = 0;
						const bool isNum = ParseIntStrict(before, parsed);
						bool okHere = false;
						if (spec.isAtLeast) {
							okHere = isNum && parsed >= spec.minOrExact;
						} else {
							okHere = (isNum && parsed == spec.minOrExact) ||
							         (spec.minOrExact == 1 && IsEnabledBool(before));
						}
						if (!okHere) {
							skeeDoc.SetLineValue(idx, spec.recommendedStr);
							++skeeChanges;
							SettingItem it{};
							it.section = skeeDoc.entries[idx].section;
							it.key = spec.key;
							it.type = SettingType::String;
							it.origStringVal = before;
							it.stringVal = spec.recommendedStr;
							it.dirty = true;
							diffSec.items.push_back(std::move(it));
						}
					}
				}
			}

			if (skeeChanges > 0) {
				if (skeeExists && !diffSec.items.empty()) {
					ModEntry mod{};
					mod.id = "racemenu:skee64.ini";
					mod.displayName = "skee64.ini";
					mod.source = ModSourceType::SkseIni;
					mod.configPath = skeePath;
					mod.sections.push_back(std::move(diffSec));
					snapshotMods.push_back(std::move(mod));
					CaptureSnapshot(snapshotMods, "racemenu_nextgen_preset");
					snapshotMods.clear();
				}
				if (!WriteFileAtomic(skeePath, skeeDoc.Dump())) {
					summary = "Failed to write skee64.ini atomically.";
					return false;
				}
			}
		}

		// 2. Disable all conflicting NOGGIN.ini head-hiding keys (=0) while keeping bFaceGuard=1 if present.
		if (nogginExists) {
			std::string nogginBytes;
			if (ReadFileBytes(nogginPath, nogginBytes, 1024u * 1024u)) {
				IniDoc nogginDoc{};
				nogginDoc.Parse(nogginBytes);
				SettingSection diffSec{};
				diffSec.name = "NOGGIN.ini";
				for (const auto& spec : kNogginSpecs) {
					const auto matches = nogginDoc.FindKeyIndices(spec.key);
					for (std::size_t idx : matches) {
						const std::string before = TrimCopy(nogginDoc.entries[idx].value);
						if (before != "0") {
							nogginDoc.SetLineValue(idx, spec.recommendedStr);
							++nogginChanges;
							SettingItem it{};
							it.section = nogginDoc.entries[idx].section;
							it.key = spec.key;
							it.type = SettingType::String;
							it.origStringVal = before;
							it.stringVal = spec.recommendedStr;
							it.dirty = true;
							diffSec.items.push_back(std::move(it));
						}
					}
				}
				const auto faceGuardMatches = nogginDoc.FindKeyIndices("bFaceGuard");
				for (std::size_t idx : faceGuardMatches) {
					const std::string before = TrimCopy(nogginDoc.entries[idx].value);
					if (before != "1") {
						nogginDoc.SetLineValue(idx, "1");
						++nogginChanges;
						SettingItem it{};
						it.section = nogginDoc.entries[idx].section;
						it.key = "bFaceGuard";
						it.type = SettingType::String;
						it.origStringVal = before;
						it.stringVal = "1";
						it.dirty = true;
						diffSec.items.push_back(std::move(it));
					}
				}
				if (nogginChanges > 0) {
					ModEntry mod{};
					mod.id = "racemenu:NOGGIN.ini";
					mod.displayName = "NOGGIN.ini";
					mod.source = ModSourceType::SkseIni;
					mod.configPath = nogginPath;
					mod.sections.push_back(std::move(diffSec));
					snapshotMods.push_back(std::move(mod));
					CaptureSnapshot(snapshotMods, "racemenu_disable_noggin");
					snapshotMods.clear();
					if (!WriteFileAtomic(nogginPath, nogginDoc.Dump())) {
						summary = "Updated skee64.ini, but failed to write NOGGIN.ini.";
						return false;
					}
				}
			}
		}

		std::ostringstream oss;
		if (skeeChanges == 0 && nogginChanges == 0) {
			if (!skeeExists && !pluginsDirExists) {
				oss << "SKSE/Plugins directory not found; no changes applied.";
				summary = oss.str();
				return false;
			}
			oss << "RaceMenu setup already optimal (0 changes needed).";
		} else {
			oss << "Applied " << skeeChanges << " skee64.ini fix(es)";
			if (nogginChanges > 0) {
				oss << " and disabled NOGGIN.ini (" << nogginChanges << " change(s))";
			}
			oss << ".";
		}
		summary = oss.str();
		return true;
	}

	namespace
	{
		void RecomputePresetStats(RaceMenuPreset& preset) noexcept
		{
			std::size_t active = 0;
			std::size_t keys = 0;
			for (const auto& m : preset.bodyMorphs) {
				keys += m.keys.size();
				if (m.IsActive()) {
					++active;
				}
			}
			preset.totalMorphs = preset.bodyMorphs.size();
			preset.activeMorphs = active;
			preset.totalKeyEntries = keys;
		}
	}  // namespace

	void BlendPresets(
		RaceMenuPreset& target,
		const RaceMenuPreset& source,
		double alpha,
		int categoryFilter)
	{
		const double a = std::clamp(alpha, 0.0, 1.0);
		if (categoryFilter < 0) {
			target.weight = std::clamp(target.weight * (1.0 - a) + source.weight * a, 0.0, 100.0);
		}
		std::map<std::string, std::size_t> targetIndex;
		for (std::size_t i = 0; i < target.bodyMorphs.size(); ++i) {
			targetIndex[target.bodyMorphs[i].name] = i;
		}
		std::map<std::string, const MorphEntry*> sourceMap;
		for (const auto& sm : source.bodyMorphs) {
			if (categoryFilter >= 0 && static_cast<int>(sm.category) != categoryFilter) {
				continue;
			}
			sourceMap[sm.name] = &sm;
		}
		// Interpolate existing morphs in target
		for (auto& tm : target.bodyMorphs) {
			if (categoryFilter >= 0 && static_cast<int>(tm.category) != categoryFilter) {
				continue;
			}
			const auto sit = sourceMap.find(tm.name);
			if (sit == sourceMap.end()) {
				for (auto& tk : tm.keys) {
					tk.value = std::clamp(tk.value * (1.0 - a), -2.0, 2.0);
				}
			} else {
				const MorphEntry& sm = *sit->second;
				for (auto& tk : tm.keys) {
					double sVal = 0.0;
					for (const auto& sk : sm.keys) {
						if (sk.key == tk.key) {
							sVal = sk.value;
							break;
						}
					}
					tk.value = std::clamp(tk.value * (1.0 - a) + sVal * a, -2.0, 2.0);
				}
				for (const auto& sk : sm.keys) {
					bool exists = false;
					for (const auto& tk : tm.keys) {
						if (tk.key == sk.key) {
							exists = true;
							break;
						}
					}
					if (!exists && std::fabs(sk.value * a) > 1e-6) {
						tm.keys.push_back({sk.key, std::clamp(sk.value * a, -2.0, 2.0)});
					}
				}
			}
		}
		// Append source-only morphs scaled by alpha
		for (const auto& sm : source.bodyMorphs) {
			if (categoryFilter >= 0 && static_cast<int>(sm.category) != categoryFilter) {
				continue;
			}
			if (targetIndex.contains(sm.name)) {
				continue;
			}
			MorphEntry added{};
			added.name = sm.name;
			added.category = sm.category;
			for (const auto& sk : sm.keys) {
				added.keys.push_back({sk.key, std::clamp(sk.value * a, -2.0, 2.0)});
			}
			if (added.IsActive(1e-6)) {
				target.bodyMorphs.push_back(std::move(added));
			}
		}
		RecomputePresetStats(target);
	}

	void ApplyArchetypeScale(
		RaceMenuPreset& preset,
		int categoryFilter,
		double multiplier)
	{
		if (!std::isfinite(multiplier)) {
			return;
		}
		for (auto& m : preset.bodyMorphs) {
			if (categoryFilter >= 0 && static_cast<int>(m.category) != categoryFilter) {
				continue;
			}
			for (auto& k : m.keys) {
				k.value = std::clamp(k.value * multiplier, -2.0, 2.0);
			}
		}
		RecomputePresetStats(preset);
	}

	void ResetCategoryMorphs(
		RaceMenuPreset& preset,
		int categoryFilter)
	{
		for (auto& m : preset.bodyMorphs) {
			if (categoryFilter >= 0 && static_cast<int>(m.category) != categoryFilter) {
				continue;
			}
			for (auto& k : m.keys) {
				k.value = 0.0;
			}
		}
		RecomputePresetStats(preset);
	}

	StudioViewportMetrics ComputeViewportMetrics(const RaceMenuPreset& preset) noexcept
	{
		StudioViewportMetrics metrics{};
		try {
			const double wClamped = std::isfinite(preset.weight) ? std::clamp(preset.weight, 0.0, 100.0) : 50.0;
			const double wNorm = (wClamped - 50.0) / 50.0; // [-1.0, +1.0]

			double shoulderSum = 0.0;
			std::size_t shoulderCount = 0;
			double waistSum = 0.0;
			std::size_t waistCount = 0;
			double hipSum = 0.0;
			std::size_t hipCount = 0;
			double headSum = 0.0;
			std::size_t headCount = 0;
			double hairSum = 0.0;
			std::size_t hairCount = 0;

			for (const auto& m : preset.bodyMorphs) {
				if (!m.IsActive()) {
					continue;
				}
				const std::size_t catIdx = static_cast<std::size_t>(m.category);
				if (catIdx < metrics.activeByCategory.size()) {
					++metrics.activeByCategory[catIdx];
				}
				const double val = m.PrimaryValue();
				if (!std::isfinite(val)) {
					continue;
				}
				const std::string low = ToLowerCopy(m.name);

				if (ContainsSubstr(low, "shoulder") || ContainsSubstr(low, "clavicle") ||
				    ContainsSubstr(low, "deltoid") || ContainsSubstr(low, "trapezius")) {
					shoulderSum += val;
					++shoulderCount;
				}
				if (ContainsSubstr(low, "waist") || ContainsSubstr(low, "abdomen") ||
				    ContainsSubstr(low, "belly") || ContainsSubstr(low, "tummy") ||
				    ContainsSubstr(low, "navel")) {
					waistSum += val;
					++waistCount;
				}
				if (ContainsSubstr(low, "hip") || ContainsSubstr(low, "glute") ||
				    ContainsSubstr(low, "pelvis") || ContainsSubstr(low, "butt") ||
				    ContainsSubstr(low, "thigh")) {
					hipSum += val;
					++hipCount;
				}
				if (ContainsSubstr(low, "head") || ContainsSubstr(low, "skull") ||
				    ContainsSubstr(low, "face") || ContainsSubstr(low, "jaw") ||
				    ContainsSubstr(low, "cheek")) {
					headSum += val;
					++headCount;
				}
				if (ContainsSubstr(low, "hair") || ContainsSubstr(low, "bangs") ||
				    ContainsSubstr(low, "volume") || ContainsSubstr(low, "length") ||
				    ContainsSubstr(low, "pony") || ContainsSubstr(low, "braid") ||
				    ContainsSubstr(low, "fringe") || ContainsSubstr(low, "tress") ||
				    ContainsSubstr(low, "hpos")) {
					hairSum += val;
					++hairCount;
				}
			}

			auto computeScale = [](double sum, std::size_t count, double weightBias) noexcept -> float {
				const double avg = (count > 0) ? (sum / static_cast<double>(count)) : 0.0;
				return std::clamp(static_cast<float>(1.0 + weightBias + avg * 0.22), 0.75f, 1.35f);
			};

			metrics.shoulderScale = computeScale(shoulderSum, shoulderCount, wNorm * 0.07);
			metrics.waistScale = computeScale(waistSum, waistCount, wNorm * 0.05);
			metrics.hipScale = computeScale(hipSum, hipCount, wNorm * 0.08);
			metrics.headScale = computeScale(headSum, headCount, wNorm * 0.015);
			metrics.hairVolume = computeScale(hairSum, hairCount, preset.hasSmpHair ? 0.06 : 0.0);

			for (const auto& raw : preset.headParts) {
				if (ClassifyHeadPartKind(raw) == "Hair") {
					metrics.primaryHairName = CleanHeadPartDisplayName(raw);
					break;
				}
			}
		} catch (...) {
			// noexcept boundary guard
		}
		return metrics;
	}

	std::vector<HeadPartEntry> ClassifyHeadParts(const RaceMenuPreset& preset)
	{
		std::vector<HeadPartEntry> out;
		out.reserve(preset.headParts.size());
		for (const auto& raw : preset.headParts) {
			HeadPartEntry entry{};
			entry.rawName = raw;
			entry.displayName = CleanHeadPartDisplayName(raw);
			entry.kind = ClassifyHeadPartKind(raw);
			entry.isSmp = IsSmpHeadPartName(raw);
			out.push_back(std::move(entry));
		}
		return out;
	}

	void SetHairColorRgb(
		RaceMenuPreset& preset,
		std::uint8_t r,
		std::uint8_t g,
		std::uint8_t b) noexcept
	{
		preset.hairColor = (static_cast<std::uint32_t>(r) << 16) |
		                   (static_cast<std::uint32_t>(g) << 8) |
		                   static_cast<std::uint32_t>(b);
	}
}  // namespace hub
