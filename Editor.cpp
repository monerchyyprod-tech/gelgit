#include "Plugin.h"

namespace
{
    const juce::Colour bgTop { 0xff17163a }, bgBottom { 0xff07101c }, panel { 0xff0b0f22 };
    const juce::Colour aqua { 0xff5ef2d6 }, violet { 0xff9b7bff }, ink { 0xffeef0ff }, muted { 0xff8b90b8 };

    juce::String tr (const char* utf8) { return juce::String::fromUTF8 (utf8); }
    juce::Font font (float size, bool bold = false, float spacing = 0.0f)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain))
                 .withExtraKerningFactor (spacing);
    }

    struct Look : juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float start, float end, juce::Slider&) override
        {
            auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
            const float size = juce::jmin (area.getWidth(), area.getHeight());
            const auto c = area.getCentre();
            const float r = size * 0.5f - 9.0f;
            const float angle = start + pos * (end - start);
            const float thick = size > 120.0f ? 6.0f : 4.0f;

            juce::Path track, value;
            track.addCentredArc (c.x, c.y, r, r, 0, start, end, true);
            value.addCentredArc (c.x, c.y, r, r, 0, start, angle, true);
            const juce::PathStrokeType stroke (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (juce::Colours::white.withAlpha (0.09f));
            g.strokePath (track, stroke);
            g.setColour (aqua.withAlpha (0.18f));
            g.strokePath (value, juce::PathStrokeType (thick * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setGradientFill (juce::ColourGradient (violet, c.x - r, c.y, aqua, c.x + r, c.y, false));
            g.strokePath (value, stroke);

            const float k = r - thick * 2.2f;
            const auto knob = juce::Rectangle<float> (k * 2, k * 2).withCentre (c);
            juce::DropShadow (juce::Colours::black.withAlpha (0.6f), (int) (k * 0.35f), { 0, (int) (k * 0.14f) })
                .drawForRectangle (g, knob.reduced (k * 0.25f).toNearestInt());
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3d66), c.x, knob.getY(),
                                                     juce::Colour (0xff11132b), c.x, knob.getBottom(), false));
            g.fillEllipse (knob);
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.drawEllipse (knob.reduced (0.5f), 1.0f);

            const auto a = c.getPointOnCircumference (k * 0.45f, angle);
            const auto b = c.getPointOnCircumference (k * 0.82f, angle);
            g.setColour (ink);
            g.drawLine ({ a, b }, thick * 0.8f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                   bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            g.setColour (on ? aqua : juce::Colours::white.withAlpha (down ? 0.18f : over ? 0.12f : 0.06f));
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (on ? aqua : juce::Colours::white.withAlpha (0.18f));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setColour (b.getToggleState() ? bgBottom : ink.withAlpha (b.isEnabled() ? 1.0f : 0.35f));
            g.setFont (font (12.5f, true, 0.08f));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
        }
    };

    struct Wave : juce::Component
    {
        explicit Wave (GelgitProcessor& p) : proc (p) {}

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            const auto state = proc.captureState();
            if (! proc.hasResult() || state != GelgitProcessor::Capture::idle)
            {
                g.setColour (muted);
                g.setFont (font (14.0f));
                const char* msg = state == GelgitProcessor::Capture::armed ? "Ses bekleniyor... şimdi çal"
                                : state == GelgitProcessor::Capture::recording ? "Kaydediliyor... bitince STOP'a bas"
                                : "CAPTURE'a bas, sonra sesini çal";
                g.drawText (tr (msg), r, juce::Justification::centred);
                return;
            }
            const auto& data = proc.getResult();
            const int total = data.getNumSamples();
            const int cols = (int) (r.getWidth() / 3.0f);
            const float top = juce::jmax (0.001f, data.getMagnitude (0, total));
            g.setGradientFill (juce::ColourGradient (violet, r.getX(), 0, aqua, r.getRight(), 0, false));
            for (int i = 0; i < cols; ++i)
            {
                const int a = (int) ((juce::int64) i * total / cols);
                const int b = (int) ((juce::int64) (i + 1) * total / cols);
                const float m = data.getMagnitude (a, juce::jmax (1, b - a)) / top;
                const float h = juce::jmax (1.5f, std::sqrt (m) * r.getHeight() * 0.92f);
                g.fillRoundedRectangle (r.getX() + i * 3.0f, r.getCentreY() - h * 0.5f, 2.0f, h, 1.0f);
            }
            if (proc.isPreviewing())
            {
                g.setColour (ink);
                g.fillRect (r.getX() + (float) proc.previewPosition() * r.getWidth(), r.getY(), 1.5f, r.getHeight());
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging || ! proc.hasResult() || e.getDistanceFromDragStart() < 6) return;
            const auto file = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                  .getChildFile ("Gelgit")
                                  .getChildFile ("Gelgit_" + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".wav")
                                  .getNonexistentSibling();
            if (! proc.writeWav (file)) return;
            dragging = true;
            juce::Component::SafePointer<Wave> safe (this);
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                [safe] { if (safe != nullptr) safe->dragging = false; });
        }
        void mouseUp (const juce::MouseEvent&) override { dragging = false; }

        GelgitProcessor& proc;
        bool dragging = false;
    };

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
        juce::String id, title;
    };

    // Tum arayuz sabit 560x640 cizilir, pencere buyuyunce olceklenir
    struct Panel : juce::Component, private juce::Timer
    {
        explicit Panel (GelgitProcessor& p) : proc (p), wave (p)
        {
            setLookAndFeel (&look);
            addAndMakeVisible (wave);
            for (auto* b : { &capture, &play, &stop, &exportButton }) addAndMakeVisible (*b);
            capture.onClick = [this] { proc.startCapture(); };
            play.onClick = [this] { proc.startPreview(); };
            stop.onClick = [this] { proc.stopAll(); };
            exportButton.onClick = [this] { save(); };

            const char* ids[] = { "length", "rate", "mix", "width", "lowcut" };
            const char* names[] = { "LENGTH", "RATE", "DRY/WET", "WIDTH", "LOW CUT" };
            for (int i = 0; i < 5; ++i)
            {
                auto& k = knobs[i];
                k.id = ids[i];
                k.title = names[i];
                addAndMakeVisible (k.slider);
                k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                              juce::MathConstants<float>::pi * 2.75f, true);
                k.link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, ids[i], k.slider);
                k.slider.onValueChange = [this] { repaint(); };
                k.slider.setDoubleClickReturnValue (true,
                    proc.params.getParameter (ids[i])->convertFrom0to1 (proc.params.getParameter (ids[i])->getDefaultValue()));
            }

            wave.setBounds (44, 112, 472, 112);
            capture.setBounds (44, 242, 112, 30);
            play.setBounds (166, 242, 80, 30);
            stop.setBounds (256, 242, 80, 30);
            exportButton.setBounds (416, 242, 100, 30);
            knobs[0].slider.setBounds (195, 306, 170, 170);
            for (int i = 1; i < 5; ++i)
                knobs[i].slider.setBounds (40 + (i - 1) * 128, 514, 96, 80);
            setSize (560, 640);
            startTimerHz (30);
        }
        ~Panel() override { setLookAndFeel (nullptr); }

        void paint (juce::Graphics& g) override
        {
            g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, 640, false));
            g.fillAll();
            g.setGradientFill (juce::ColourGradient (violet.withAlpha (0.30f), 280, 391,
                                                     violet.withAlpha (0.0f), 280, 600, true));
            g.fillRect (getLocalBounds());

            g.setColour (juce::Colours::white.withAlpha (0.035f));   // dalga deseni
            for (int k = 0; k < 14; ++k)
            {
                juce::Path p;
                const float y = 300.0f + k * 24.0f;
                p.startNewSubPath (0, y);
                for (int x = 8; x <= 560; x += 8)
                    p.lineTo ((float) x, y + std::sin (x * 0.018f + k * 0.55f) * 11.0f);
                g.strokePath (p, juce::PathStrokeType (1.2f));
            }

            const juce::Rectangle<float> screen (24, 24, 512, 264);
            g.setColour (panel.withAlpha (0.92f));
            g.fillRoundedRectangle (screen, 18);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (screen, 18, 1.0f);

            g.setColour (ink);
            g.setFont (font (28.0f, true, 0.28f));
            g.drawText (tr ("GELGİT"), 44, 40, 260, 34, juce::Justification::centredLeft);
            g.setColour (aqua);
            g.setFont (font (11.0f, true, 0.22f));
            g.drawText ("REVERSE REVERB", 45, 74, 260, 16, juce::Justification::centredLeft);
            g.setColour (muted);
            g.setFont (font (12.0f));
            g.drawText (tr ("Dalgayı DAW'a sürükle  ↗"), 296, 46, 220, 20, juce::Justification::centredRight);

            for (int i = 0; i < 5; ++i)
            {
                auto b = knobs[i].slider.getBounds();
                auto row = juce::Rectangle<int> (b.getCentreX() - 70, b.getBottom() + 2, 140, 16);
                g.setColour (muted);
                g.setFont (font (11.0f, true, 0.16f));
                g.drawText (knobs[i].title, row, juce::Justification::centred);
                g.setColour (ink);
                g.setFont (font (i == 0 ? 17.0f : 13.0f, true));
                g.drawText (proc.params.getParameter (knobs[i].id)->getCurrentValueAsText(),
                            row.translated (0, 17).withHeight (i == 0 ? 20 : 16), juce::Justification::centred);
            }
        }

        void timerCallback() override
        {
            capture.setToggleState (proc.captureState() != GelgitProcessor::Capture::idle, juce::dontSendNotification);
            play.setToggleState (proc.isPreviewing(), juce::dontSendNotification);
            play.setEnabled (proc.hasResult());
            exportButton.setEnabled (proc.hasResult());
            wave.repaint();
            repaint (0, 300, 560, 340);
        }

        void save()
        {
            chooser = std::make_unique<juce::FileChooser> ("WAV olarak kaydet",
                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Gelgit.wav"), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::warnAboutOverwriting,
                [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f != juce::File() && ! proc.writeWav (f.withFileExtension ("wav")))
                        juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                     "Gelgit", "Dosya kaydedilemedi.");
                });
        }

        GelgitProcessor& proc;
        Look look;
        Wave wave;
        juce::TextButton capture { "CAPTURE" }, play { "PLAY" }, stop { "STOP" }, exportButton { "EXPORT" };
        Knob knobs[5];
        std::unique_ptr<juce::FileChooser> chooser;
    };

    struct Editor : juce::AudioProcessorEditor
    {
        explicit Editor (GelgitProcessor& p) : AudioProcessorEditor (p), content (p)
        {
            addAndMakeVisible (content);
            setResizable (true, true);
            setResizeLimits (420, 480, 1120, 1280);
            getConstrainer()->setFixedAspectRatio (560.0 / 640.0);
            setSize (560, 640);
        }
        void resized() override { content.setTransform (juce::AffineTransform::scale (getWidth() / 560.0f)); }
        Panel content;
    };
}

juce::AudioProcessorEditor* GelgitProcessor::createEditor() { return new Editor (*this); }
