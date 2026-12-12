/* Font.cpp
Copyright (c) 2014-2020 by Michael Zahniser

Endless Sky is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later version.

Endless Sky is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with
this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include "Font.h"

#include "Alignment.h"
#include "../Color.h"
#include "DisplayText.h"
#include "../GameData.h"
#include "../image/ImageBuffer.h"
#include "../image/ImageFileData.h"
#include "../Point.h"
#include "../Preferences.h"
#include "../Screen.h"
#include "Truncate.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace std;

namespace {
	bool showUnderlines = false;
	const int KERN = 2;
	const float UNDERLINE_OFFSET = 2.f;
	// Text that is wider than its layout is condensed down to this scale before
	// it is truncated. 0.75 keeps 14 px text readable while fitting most longer
	// translations (Russian is typically 10-30% wider than English).
	const float MIN_FIT_SCALE = .75f;

	/// Decode one UTF-8 code point from it and advance the pointer. Invalid
	/// sequences are replaced with U+FFFD so that the caller cannot get stuck.
	char32_t DecodeCodePoint(const char *&it)
	{
		const unsigned char lead = static_cast<unsigned char>(*it);
		if(lead < 0x80)
		{
			if(lead)
				++it;
			return lead;
		}

		int bytes = 0;
		char32_t value = 0;
		if((lead & 0xE0) == 0xC0)
		{
			bytes = 2;
			value = lead & 0x1F;
		}
		else if((lead & 0xF0) == 0xE0)
		{
			bytes = 3;
			value = lead & 0x0F;
		}
		else if((lead & 0xF8) == 0xF0)
		{
			bytes = 4;
			value = lead & 0x07;
		}
		else
		{
			++it;
			return 0xFFFD;
		}

		++it;
		for(int i = 1; i < bytes; ++i)
		{
			const unsigned char c = static_cast<unsigned char>(*it);
			if((c & 0xC0) != 0x80)
				return 0xFFFD;
			value = (value << 6) | (c & 0x3F);
			++it;
		}
		return value;
	}


	// Move a byte offset left to the beginning of the UTF-8 sequence it points into.
	size_t CodePointStartAtOrBefore(const string &str, size_t pos)
	{
		if(pos >= str.size())
			return str.size();
		while(pos > 0 && (static_cast<unsigned char>(str[pos]) & 0xC0) == 0x80)
			--pos;
		return pos;
	}


	// Move a byte offset right to the next UTF-8 sequence boundary.
	size_t CodePointStartAtOrAfter(const string &str, size_t pos)
	{
		if(pos >= str.size())
			return str.size();
		while(pos < str.size() && (static_cast<unsigned char>(str[pos]) & 0xC0) == 0x80)
			++pos;
		return pos;
	}


	/// Shared VAO and VBO quad (0,0) -> (1,1)
	GLuint vao = 0;
	GLuint vbo = 0;

	GLint colorI = 0;
	GLint scaleI = 0;
	GLint glyphSizeI = 0;
	GLint glyphI = 0;
	GLint aspectI = 0;
	GLint positionI = 0;

	GLint vertI;
	GLint cornerI;

	void EnableAttribArrays()
	{
		// Connect the xy to the "vert" attribute of the vertex shader.
		constexpr auto stride = 4 * sizeof(GLfloat);
		glEnableVertexAttribArray(vertI);
		glVertexAttribPointer(vertI, 2, GL_FLOAT, GL_FALSE, stride, nullptr);

		glEnableVertexAttribArray(cornerI);
		glVertexAttribPointer(cornerI, 2, GL_FLOAT, GL_FALSE,
			stride, reinterpret_cast<const GLvoid *>(2 * sizeof(GLfloat)));
	}
}



Font::Font(const filesystem::path &imagePath)
{
	Load(imagePath);
}



void Font::Load(const filesystem::path &imagePath)
{
	// Load the texture.
	ImageBuffer image;
	if(!image.Read(ImageFileData(imagePath)))
		return;

	LoadTexture(image);
	CalculateAdvances(image);
	SetUpShader(image.Width() / GLYPHS, image.Height());
	widthEllipses = WidthRawString("...");
}



void Font::Draw(const DisplayText &text, const Point &point, const Color &color) const
{
	DrawAliased(text, round(point.X()), round(point.Y()), color);
}



void Font::DrawAliased(const DisplayText &text, double x, double y, const Color &color) const
{
	int width = -1;
	float xScale = 1.f;
	const string fittedText = FittedText(text, width, xScale, ' ');
	const auto &layout = text.GetLayout();
	if(layout.width >= 0)
	{
		if(layout.align == Alignment::CENTER)
			x += (layout.width - width) / 2.;
		else if(layout.align == Alignment::RIGHT)
			x += layout.width - width;
	}
	DrawAliased(fittedText, x, y, color, xScale);
}



void Font::Draw(const string &str, const Point &point, const Color &color) const
{
	DrawAliased(str, round(point.X()), round(point.Y()), color);
}



void Font::DrawAliased(const string &str, double x, double y, const Color &color) const
{
	DrawAliased(str, x, y, color, 1.f);
}



void Font::DrawAliased(const string &str, double x, double y, const Color &color, float xScale) const
{
	glUseProgram(shader->Object());
	glBindTexture(GL_TEXTURE_2D, texture);
	if(OpenGL::HasVaoSupport())
		glBindVertexArray(vao);
	else
	{
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		EnableAttribArrays();
	}

	glUniform4fv(colorI, 1, color.Get());

	// Update the scale, only if the screen size has changed.
	if(Screen::Width() != screenWidth || Screen::Height() != screenHeight)
	{
		screenWidth = Screen::Width();
		screenHeight = Screen::Height();
		scale[0] = 2.f / screenWidth;
		scale[1] = -2.f / screenHeight;
	}
	glUniform2fv(scaleI, 1, scale);
	glUniform2f(glyphSizeI, glyphWidth * xScale, glyphHeight);

	GLfloat textPos[2] = {
		static_cast<float>(x - 1.),
		static_cast<float>(y)};
	int previous = 0;
	bool isAfterSpace = true;
	bool underlineChar = false;
	bool doubleUnderlineChar = false;
	const int underscoreGlyph = max(0, min(GLYPHS - 1, '_' - 32));

	const char *it = str.c_str();
	while(*it)
	{
		const char32_t c = DecodeCodePoint(it);
		if(c == '_')
		{
			if(underlineChar)
				doubleUnderlineChar = true;
			underlineChar = showUnderlines;
			continue;
		}

		int glyph = Glyph(c, isAfterSpace);
		if(c != '"' && c != '\'')
			isAfterSpace = !glyph;
		if(!glyph)
		{
			textPos[0] += space * xScale;
			continue;
		}

		glUniform1i(glyphI, glyph);
		glUniform1f(aspectI, 1.f);

		textPos[0] += (advance[previous * GLYPHS + glyph] + KERN) * xScale;
		glUniform2fv(positionI, 1, textPos);

		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

		if(underlineChar)
		{
			glUniform1i(glyphI, underscoreGlyph);
			glUniform1f(aspectI, static_cast<float>(advance[glyph * GLYPHS] + KERN)
				/ (advance[underscoreGlyph * GLYPHS] + KERN));

			glUniform2fv(positionI, 1, textPos);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

			if(doubleUnderlineChar)
			{
				GLfloat underlinePos[2] = {textPos[0], textPos[1] + UNDERLINE_OFFSET};
				glUniform2fv(positionI, 1, underlinePos);
				glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
				doubleUnderlineChar = false;
			}

			underlineChar = false;
		}

		previous = glyph;
	}

	if(OpenGL::HasVaoSupport())
		glBindVertexArray(0);
	else
	{
		glDisableVertexAttribArray(vertI);
		glDisableVertexAttribArray(cornerI);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
	}
	glUseProgram(0);
}



int Font::Width(const string &str, char after) const
{
	return WidthRawString(str.c_str(), after);
}



int Font::FormattedWidth(const DisplayText &text, char after) const
{
	int width = -1;
	float xScale = 1.f;
	FittedText(text, width, xScale, after);
	return width;
}



int Font::Height() const noexcept
{
	return height;
}



int Font::Space() const noexcept
{
	return space;
}



void Font::ShowUnderlines(bool show) noexcept
{
	showUnderlines = show || Preferences::Has("Always underline shortcuts");
}



int Font::Glyph(char32_t c, bool isAfterSpace) noexcept
{
	// Curly quotes: use the typographic glyphs at the start of a quoted word.
	if(c == '\'' && isAfterSpace)
		return 174;
	if(c == '"' && isAfterSpace)
		return 171;

	// Non-breaking and other Unicode spaces are drawn as a plain space.
	if(c == 0x00A0 || c == 0x202F)
		return 0;

	// Slots 0..97 keep the original ASCII atlas layout unchanged.
	if(c >= 32 && c <= 126)
		return static_cast<int>(c) - 32;

	// Russian Cyrillic: U+0410..U+044F, plus capital and small Yo.
	if(c >= 0x0410 && c <= 0x044F)
		return 98 + static_cast<int>(c - 0x0410);
	if(c == 0x0401)
		return 162;
	if(c == 0x0451)
		return 163;

	// Punctuation used by the Russian translation.
	switch(c)
	{
		case 0x2116: return 164; // numero sign
		case 0x00AB: return 165; // left guillemet
		case 0x00BB: return 166; // right guillemet
		case 0x2013: return 167; // en dash
		case 0x2014: return 168; // em dash
		case 0x2026: return 169; // ellipsis
		case 0x201E: return 170; // low double quote
		case 0x201C: return 171; // left double quote
		case 0x201D: return 172; // right double quote
		case 0x201A: return 173; // low single quote
		case 0x2018: return 174; // left single quote
		case 0x2019: return 175; // right single quote
		case 0x2022: return 176; // bullet
		default: return 0;
	}
}



void Font::LoadTexture(ImageBuffer &image)
{
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.Width(), image.Height(), 0,
		GL_RGBA, GL_UNSIGNED_BYTE, image.Pixels());
}



void Font::CalculateAdvances(ImageBuffer &image)
{
	// Get the format and size of the surface.
	int width = image.Width() / GLYPHS;
	height = image.Height();
	unsigned mask = 0xFF000000;
	unsigned half = 0xC0000000;
	int pitch = image.Width();

	// advance[previous * GLYPHS + next] is the x advance for each glyph pair.
	// There is no advance if the previous value is 0, i.e. we are at the very
	// start of a string.
	memset(advance, 0, GLYPHS * sizeof(advance[0]));
	for(int previous = 1; previous < GLYPHS; ++previous)
		for(int next = 0; next < GLYPHS; ++next)
		{
			int maxD = 0;
			int glyphWidth = 0;
			uint32_t *begin = image.Pixels();
			for(int y = 0; y < height; ++y)
			{
				// Find the last non-empty pixel in the previous glyph.
				uint32_t *pend = begin + previous * width;
				uint32_t *pit = pend + width;
				while(pit != pend && (*--pit & mask) < half) {}
				int distance = (pit - pend) + 1;
				glyphWidth = max(distance, glyphWidth);

				// Special case: if "next" is zero (i.e. end of line of text),
				// calculate the full width of this character. Otherwise:
				if(next)
				{
					// Find the first non-empty pixel in this glyph.
					uint32_t *nit = begin + next * width;
					uint32_t *nend = nit + width;
					while(nit != nend && (*nit++ & mask) < half) {}

					// How far apart do you want these glyphs drawn? If drawn at
					// an advance of "width", there would be:
					// pend + width - pit   <- pixels after the previous glyph.
					// nit - (nend - width) <- pixels before the next glyph.
					// So for zero kerning distance, you would want:
					distance += 1 - (nit - (nend - width));
				}
				maxD = max(maxD, distance);

				// Update the pointer to point to the beginning of the next row.
				begin += pitch;
			}
			// This is a fudge factor to avoid over-kerning, especially for the
			// underscore and for glyph combinations like AV.
			advance[previous * GLYPHS + next] = max(maxD, glyphWidth - 4) / 2;
		}

	// Set the space size based on the character width.
	width /= 2;
	height /= 2;
	space = (width + 3) / 6 + 1;
}



void Font::SetUpShader(float glyphW, float glyphH)
{
	glyphWidth = glyphW * .5f;
	glyphHeight = glyphH * .5f;

	shader = GameData::Shaders().Get("font");
	// Initialize the shared parameters only once
	if(!vbo)
	{
		vertI = shader->Attrib("vert");
		cornerI = shader->Attrib("corner");

		glUseProgram(shader->Object());
		glUniform1i(shader->Uniform("tex"), 0);
		glUseProgram(0);

		// Create the VAO and VBO.
		if(OpenGL::HasVaoSupport())
		{
			glGenVertexArrays(1, &vao);
			glBindVertexArray(vao);
		}

		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);

		GLfloat vertices[] = {
				0.f, 0.f, 0.f, 0.f,
				0.f, 1.f, 0.f, 1.f,
				1.f, 0.f, 1.f, 0.f,
				1.f, 1.f, 1.f, 1.f
		};
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

		if(OpenGL::HasVaoSupport())
			EnableAttribArrays();

		glBindBuffer(GL_ARRAY_BUFFER, 0);
		if(OpenGL::HasVaoSupport())
			glBindVertexArray(0);

		colorI = shader->Uniform("color");
		scaleI = shader->Uniform("scale");
		glyphSizeI = shader->Uniform("glyphSize");
		glyphI = shader->Uniform("glyph");
		aspectI = shader->Uniform("aspect");
		positionI = shader->Uniform("position");
	}

	// We must update the screen size next time we draw.
	screenWidth = 0;
	screenHeight = 0;
}



int Font::WidthRawString(const char *str, char after) const noexcept
{
	int width = 0;
	int previous = 0;
	bool isAfterSpace = true;

	const char *it = str;
	while(*it)
	{
		const char32_t c = DecodeCodePoint(it);
		if(c == '_')
			continue;

		int glyph = Glyph(c, isAfterSpace);
		if(c != '"' && c != '\'')
			isAfterSpace = !glyph;
		if(!glyph)
			width += space;
		else
		{
			width += advance[previous * GLYPHS + glyph] + KERN;
			previous = glyph;
		}
	}
	width += advance[previous * GLYPHS + Glyph(static_cast<unsigned char>(after), false)];

	return width;
}



// Resolve the text that should actually be drawn for the given layout. A
// positive layout width is a hard cell: if the string is wider, it is condensed
// horizontally (instead of overlapping the next UI element). If it would have
// to be condensed below MIN_FIT_SCALE, it is truncated with an ellipsis too.
string Font::FittedText(const DisplayText &text, int &width, float &xScale, char after) const
{
	width = -1;
	xScale = 1.f;

	const Layout &layout = text.GetLayout();
	int truncatedWidth = -1;
	string result = TruncateText(text, truncatedWidth);
	const int naturalWidth = WidthRawString(result.c_str(), after);

	if(layout.width < 0)
	{
		width = naturalWidth;
		return result;
	}
	if(layout.truncate != Truncate::NONE)
	{
		width = truncatedWidth < 0 ? naturalWidth : truncatedWidth;
		return result;
	}
	// A zero-width cell with no truncation is how the interface format encodes
	// "the text decides its own width" (a label with only a "from" point).
	if(layout.width == 0)
	{
		width = naturalWidth;
		return result;
	}
	if(!layout.fit || naturalWidth <= layout.width)
	{
		width = naturalWidth;
		return result;
	}

	xScale = max(MIN_FIT_SCALE, static_cast<float>(layout.width) / naturalWidth);
	// If the text is still too wide at the minimum readable scale, truncate it.
	if(naturalWidth * xScale > layout.width)
	{
		int target = static_cast<int>(layout.width / xScale);
		result = TruncateBack(result, target);
	}
	width = max(1, static_cast<int>(round(WidthRawString(result.c_str(), after) * xScale)));
	return result;
}



// Param width will be set to the width of the return value, unless the layout width is negative.
string Font::TruncateText(const DisplayText &text, int &width) const
{
	width = -1;
	const auto &layout = text.GetLayout();
	const string &str = text.GetText();
	if(layout.width < 0 || (layout.align == Alignment::LEFT && layout.truncate == Truncate::NONE))
		return str;
	width = layout.width;
	switch(layout.truncate)
	{
		case Truncate::NONE:
			width = WidthRawString(str.c_str());
			return str;
		case Truncate::FRONT:
			return TruncateFront(str, width);
		case Truncate::MIDDLE:
			return TruncateMiddle(str, width);
		case Truncate::BACK:
		default:
			return TruncateBack(str, width);
	}
}



string Font::TruncateBack(const string &str, int &width) const
{
	return TruncateEndsOrMiddle(str, width,
		[](const string &str, int charCount)
		{
			return str.substr(0, CodePointStartAtOrBefore(str, charCount)) + "...";
		});
}



string Font::TruncateFront(const string &str, int &width) const
{
	return TruncateEndsOrMiddle(str, width,
		[](const string &str, int charCount)
		{
			const size_t start = CodePointStartAtOrAfter(str, str.size() - charCount);
			return "..." + str.substr(start);
		});
}



string Font::TruncateMiddle(const string &str, int &width) const
{
	return TruncateEndsOrMiddle(str, width,
		[](const string &str, int charCount)
		{
			const size_t front = CodePointStartAtOrBefore(str, (charCount + 1) / 2);
			const size_t back = CodePointStartAtOrAfter(str, str.size() - charCount / 2);
			return str.substr(0, front) + "..." + str.substr(back);
		});
}



string Font::TruncateEndsOrMiddle(const string &str, int &width,
	function<string(const string &, int)> getResultString) const
{
	int firstWidth = WidthRawString(str.c_str());
	if(firstWidth <= width)
	{
		width = firstWidth;
		return str;
	}

	int workingChars = 0;
	int workingWidth = 0;

	int low = 0, high = str.size() - 1;
	while(low <= high)
	{
		// Think "how many chars to take from both ends, omitting in the middle".
		int nextChars = (low + high) / 2;
		int nextWidth = WidthRawString(getResultString(str, nextChars).c_str());
		if(nextWidth <= width)
		{
			if(nextChars > workingChars)
			{
				workingChars = nextChars;
				workingWidth = nextWidth;
			}
			low = nextChars + (nextChars == low);
		}
		else
			high = nextChars - 1;
	}
	width = workingWidth;
	return getResultString(str, workingChars);
}
