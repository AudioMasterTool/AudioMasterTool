#include "score/PdfWriter.h"
#include "i18n/I18n.h"

#include <cmath>

namespace amt::score
{
    namespace
    {
        juce::String num (float v)
        {
            if (std::abs (v) < 0.0005f)
                return "0";
            auto s = juce::String (v, 3);
            if (s.containsChar ('.'))
                s = s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            return s;
        }

        /** Contexto de dibujo que escribe operadores PDF. */
        class PdfContext final : public juce::LowLevelGraphicsContext
        {
        public:
            PdfContext (juce::MemoryOutputStream& output, float w, float h)
                : out (output), pageHeight (h), clip (0, 0, juce::roundToInt (w), juce::roundToInt (h))
            {
                stack.push_back ({});
            }

            bool isVectorDevice() const override { return true; }
            void setOrigin (juce::Point<int> o) override { state().transform = juce::AffineTransform::translation (static_cast<float> (o.x), static_cast<float> (o.y)).followedBy (state().transform); }
            void addTransform (const juce::AffineTransform& t) override { state().transform = t.followedBy (state().transform); }
            float getPhysicalPixelScaleFactor() const override { return 1.0f; }

            bool clipToRectangle (const juce::Rectangle<int>&) override { return true; }
            bool clipToRectangleList (const juce::RectangleList<int>&) override { return true; }
            void excludeClipRectangle (const juce::Rectangle<int>&) override {}
            void clipToPath (const juce::Path&, const juce::AffineTransform&) override {}
            void clipToImageAlpha (const juce::Image&, const juce::AffineTransform&) override {}
            bool clipRegionIntersects (const juce::Rectangle<int>&) override { return true; }
            juce::Rectangle<int> getClipBounds() const override
            {
                return clip.toFloat().transformedBy (stack.back().transform.inverted()).getSmallestIntegerContainer();
            }
            bool isClipEmpty() const override { return false; }

            void saveState() override    { stack.push_back (stack.back()); }
            void restoreState() override { if (stack.size() > 1) stack.pop_back(); }
            void beginTransparencyLayer (float) override { saveState(); }
            void endTransparencyLayer() override         { restoreState(); }

            void setFill (const juce::FillType& f) override
            {
                state().colour = f.isColour() ? f.colour : (f.isGradient() ? f.gradient->getColourAtPosition (0.5) : juce::Colours::black);
            }
            void setOpacity (float o) override { state().opacity = o; }
            void setInterpolationQuality (juce::Graphics::ResamplingQuality) override {}

            void fillRect (const juce::Rectangle<int>& r, bool) override { fillRect (r.toFloat()); }
            void fillRect (const juce::Rectangle<float>& r) override
            {
                juce::Path p;
                p.addRectangle (r);
                fillPath (p, {});
            }
            void fillRectList (const juce::RectangleList<float>& list) override
            {
                for (const auto& r : list)
                    fillRect (r);
            }

            void fillPath (const juce::Path& path, const juce::AffineTransform& t) override
            {
                const auto transform = t.followedBy (state().transform);
                if (! writeColour())
                    return;
                juce::Path::Iterator it (path);
                float lastX = 0.0f, lastY = 0.0f;
                bool any = false;
                auto map = [this, &transform] (float x, float y)
                {
                    transform.transformPoint (x, y);
                    return juce::Point<float> (x, pageHeight - y);
                };
                while (it.next())
                {
                    switch (it.elementType)
                    {
                        case juce::Path::Iterator::startNewSubPath:
                        {
                            const auto p = map (it.x1, it.y1);
                            out << num (p.x) << ' ' << num (p.y) << " m\n";
                            lastX = it.x1; lastY = it.y1;
                            any = true;
                            break;
                        }
                        case juce::Path::Iterator::lineTo:
                        {
                            const auto p = map (it.x1, it.y1);
                            out << num (p.x) << ' ' << num (p.y) << " l\n";
                            lastX = it.x1; lastY = it.y1;
                            break;
                        }
                        case juce::Path::Iterator::quadraticTo:
                        {
                            // Cuadrática -> cúbica
                            const float c1x = lastX + 2.0f / 3.0f * (it.x1 - lastX), c1y = lastY + 2.0f / 3.0f * (it.y1 - lastY);
                            const float c2x = it.x2 + 2.0f / 3.0f * (it.x1 - it.x2), c2y = it.y2 + 2.0f / 3.0f * (it.y1 - it.y2);
                            const auto a = map (c1x, c1y), b = map (c2x, c2y), c = map (it.x2, it.y2);
                            out << num (a.x) << ' ' << num (a.y) << ' ' << num (b.x) << ' ' << num (b.y) << ' '
                                << num (c.x) << ' ' << num (c.y) << " c\n";
                            lastX = it.x2; lastY = it.y2;
                            break;
                        }
                        case juce::Path::Iterator::cubicTo:
                        {
                            const auto a = map (it.x1, it.y1), b = map (it.x2, it.y2), c = map (it.x3, it.y3);
                            out << num (a.x) << ' ' << num (a.y) << ' ' << num (b.x) << ' ' << num (b.y) << ' '
                                << num (c.x) << ' ' << num (c.y) << " c\n";
                            lastX = it.x3; lastY = it.y3;
                            break;
                        }
                        case juce::Path::Iterator::closePath:
                            out << "h\n";
                            break;
                        default:
                            break;
                    }
                }
                if (any)
                    out << (path.isUsingNonZeroWinding() ? "f\n" : "f*\n");
            }

            void drawImage (const juce::Image&, const juce::AffineTransform&) override {}
            void drawLine (const juce::Line<float>& line) override { drawLineWithThickness (line, 1.0f); }
            void drawLineWithThickness (const juce::Line<float>& line, float thickness) override
            {
                juce::Path p;
                p.addLineSegment (line, thickness);
                fillPath (p, {});
            }
            void setFont (const juce::Font& f) override { font = f; }
            const juce::Font& getFont() override { return font; }
            void drawGlyphs (juce::Span<const uint16_t>, juce::Span<const juce::Point<float>>, const juce::AffineTransform&) override {}
            std::unique_ptr<juce::ImageType> getPreferredImageTypeForTemporaryImages() const override
            {
                return std::make_unique<juce::SoftwareImageType>();
            }
            uint64_t getFrameId() const override { return 0; }

        private:
            struct State
            {
                juce::AffineTransform transform;
                juce::Colour colour { juce::Colours::black };
                float opacity = 1.0f;
            };
            State& state() { return stack.back(); }

            bool writeColour()
            {
                // La transparencia se aproxima mezclando con el blanco del papel
                const auto c = state().colour;
                const float a = c.getFloatAlpha() * state().opacity;
                if (a <= 0.003f)
                    return false;
                const auto mixed = juce::Colours::white.interpolatedWith (c.withAlpha (1.0f), a);
                if (mixed != lastColour)
                {
                    out << num (mixed.getFloatRed()) << ' ' << num (mixed.getFloatGreen()) << ' ' << num (mixed.getFloatBlue()) << " rg\n";
                    lastColour = mixed;
                }
                return true;
            }

            juce::MemoryOutputStream& out;
            float pageHeight;
            juce::Rectangle<int> clip;
            std::vector<State> stack;
            juce::Font font { juce::FontOptions() };
            juce::Colour lastColour { 0x00000000 };
        };

        juce::String pdfText (const juce::String& s)
        {
            // Texto en UTF-16BE con BOM, como cadena hexadecimal
            juce::String hex ("<FEFF");
            for (auto c : s)
            {
                const auto v = static_cast<juce::uint32> (c);
                if (v > 0xffff)
                {
                    const auto x = v - 0x10000;
                    hex << juce::String::toHexString (static_cast<int> (0xd800 + (x >> 10))).paddedLeft ('0', 4)
                        << juce::String::toHexString (static_cast<int> (0xdc00 + (x & 0x3ff))).paddedLeft ('0', 4);
                }
                else
                {
                    hex << juce::String::toHexString (static_cast<int> (v)).paddedLeft ('0', 4);
                }
            }
            return hex + ">";
        }
    }

    void PdfDocument::addPage (float width, float height, const PaintFunction& paint)
    {
        juce::MemoryOutputStream content;
        {
            PdfContext context (content, width, height);
            juce::Graphics g (context);
            if (paint)
                paint (g);
        }
        pages.push_back ({ width, height, content.getMemoryBlock() });
    }

    bool PdfDocument::write (const juce::File& file, const juce::String& title, juce::String& error) const
    {
        juce::MemoryOutputStream pdf;
        std::vector<juce::int64> offsets;
        auto beginObject = [&] (int id)
        {
            if (static_cast<int> (offsets.size()) < id)
                offsets.resize (static_cast<size_t> (id));
            offsets[static_cast<size_t> (id - 1)] = pdf.getPosition();
            pdf << id << " 0 obj\n";
        };

        static const char header[] = "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
        pdf.write (header, sizeof (header) - 1);
        const int numPages = static_cast<int> (pages.size());
        // 1 catálogo, 2 páginas, 3 información, luego (página, contenido) por cada página
        beginObject (1);
        pdf << "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
        beginObject (2);
        pdf << "<< /Type /Pages /Count " << numPages << " /Kids [";
        for (int i = 0; i < numPages; ++i)
            pdf << ' ' << (4 + i * 2) << " 0 R";
        pdf << " ] >>\nendobj\n";
        beginObject (3);
        pdf << "<< /Title " << pdfText (title) << " /Producer " << pdfText ("AudioMasterTool") << " >>\nendobj\n";

        for (int i = 0; i < numPages; ++i)
        {
            const auto& page = pages[static_cast<size_t> (i)];
            const int pageId = 4 + i * 2;
            beginObject (pageId);
            pdf << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << num (page.width) << ' ' << num (page.height)
                << "] /Resources << >> /Contents " << (pageId + 1) << " 0 R >>\nendobj\n";

            juce::MemoryOutputStream compressed;
            {
                juce::GZIPCompressorOutputStream zip (compressed, 9);
                zip.write (page.content.getData(), page.content.getSize());
                zip.flush();
            }
            beginObject (pageId + 1);
            pdf << "<< /Length " << static_cast<juce::int64> (compressed.getDataSize()) << " /Filter /FlateDecode >>\nstream\n";
            pdf.write (compressed.getData(), compressed.getDataSize());
            pdf << "\nendstream\nendobj\n";
        }

        const auto xref = pdf.getPosition();
        pdf << "xref\n0 " << static_cast<int> (offsets.size() + 1) << "\n0000000000 65535 f \n";
        for (auto o : offsets)
            pdf << juce::String (o).paddedLeft ('0', 10) << " 00000 n \n";
        pdf << "trailer\n<< /Size " << static_cast<int> (offsets.size() + 1) << " /Root 1 0 R /Info 3 0 R >>\nstartxref\n"
            << xref << "\n%%EOF\n";

        juce::TemporaryFile temp (file);
        if (! temp.getFile().replaceWithData (pdf.getData(), pdf.getDataSize()) || ! temp.overwriteTargetFileWithTemporary())
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo guardar ")) + file.getFullPathName();
            return false;
        }
        return true;
    }
}
