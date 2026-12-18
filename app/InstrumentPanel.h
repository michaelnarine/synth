#pragma once

#include <plugins/InstrumentPlugin.h>

#include <juce_gui_basics/juce_gui_basics.h>

namespace synth
{
/** Knobs and menus for every control of an instrument, boxed by group and wrapped to fit. */
class InstrumentPanel : public juce::Component
{
public:
    void show (Instrument& instrument)
    {
        groups.clear();

        for (const auto& control : instrument.getControls())
        {
            const juce::String name (control.spec.group);

            if (groups.isEmpty() || groups.getLast()->box.getText() != name)
            {
                auto* group = groups.add (new Group());
                group->box.setText (name);
                addAndMakeVisible (group->box);
            }

            auto* item = groups.getLast()->items.add (new Item (control));
            addAndMakeVisible (item->label);
            addAndMakeVisible (*item->editor);
        }

        setSize (getWidth(), layout (getWidth()));
    }

    /** Picks up changes made elsewhere, such as loading a preset. */
    void refresh()
    {
        for (auto* group : groups)
            for (auto* item : group->items)
                item->refresh();
    }

    /** Positions everything for this width and returns the height needed. */
    int layout (int width)
    {
        int x = 0, y = 0;

        for (auto* group : groups)
        {
            const int boxWidth = group->items.size() * cellWidth + 2 * padding;

            if (x > 0 && x + boxWidth > width)
            {
                x = 0;
                y += boxHeight + padding;
            }

            group->box.setBounds (x, y, boxWidth, boxHeight);

            for (int i = 0; i < group->items.size(); ++i)
            {
                auto* item = group->items.getUnchecked (i);
                const juce::Rectangle<int> cell (x + padding + i * cellWidth, y + 16, cellWidth, boxHeight - 20);
                item->label.setBounds (cell.withHeight (16));

                if (item->isMenu)
                    item->editor->setBounds (cell.withTrimmedTop (32).withHeight (24).reduced (1, 0));
                else
                    item->editor->setBounds (cell.withTrimmedTop (16));
            }

            x += boxWidth + padding;
        }

        return y + boxHeight;
    }

    void resized() override     { layout (getWidth()); }

private:
    static constexpr int cellWidth = 82, boxHeight = 112, padding = 6;

    struct Item
    {
        explicit Item (const Instrument::Control& control)
            : parameter (control.parameter), isMenu (control.spec.choices != nullptr)
        {
            label.setText (control.spec.name, juce::dontSendNotification);
            label.setJustificationType (juce::Justification::centred);
            label.setFont (juce::FontOptions (13.0f));

            auto* p = parameter.get();

            if (isMenu)
            {
                auto menu = std::make_unique<juce::ComboBox>();
                menu->addItemList (juce::StringArray::fromTokens (control.spec.choices, "|", {}), 1);
                menu->onChange = [p, m = menu.get()] { p->setParameter (static_cast<float> (m->getSelectedItemIndex()), juce::sendNotification); };
                menu->setWantsKeyboardFocus (false);
                editor = std::move (menu);
            }
            else
            {
                auto slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag,
                                                              juce::Slider::TextBoxBelow);
                const auto range = p->valueRange;
                slider->setNormalisableRange ({ range.start, range.end,
                                                static_cast<double> (range.interval),
                                                static_cast<double> (range.skew) });
                slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, cellWidth - 6, 16);
                slider->textFromValueFunction = [whole = range.interval >= 1.0f] (double v)
                {
                    const auto size = std::abs (v);
                    return juce::String (v, whole || size >= 100.0 ? 0 : (size > 0.0 && size < 0.1 ? 3 : 2));
                };
                slider->setDoubleClickReturnValue (true, control.spec.defaultValue);
                slider->onDragStart = [p] { p->parameterChangeGestureBegin(); };
                slider->onDragEnd = [p] { p->parameterChangeGestureEnd(); };
                slider->onValueChange = [p, s = slider.get()] { p->setParameter (static_cast<float> (s->getValue()), juce::sendNotification); };
                slider->setWantsKeyboardFocus (false);
                editor = std::move (slider);
            }

            refresh();
        }

        void refresh()
        {
            const auto value = parameter->getCurrentBaseValue();

            if (auto* menu = dynamic_cast<juce::ComboBox*> (editor.get()))
            {
                menu->setSelectedItemIndex (juce::roundToInt (value), juce::dontSendNotification);
            }
            else if (auto* slider = dynamic_cast<juce::Slider*> (editor.get()))
            {
                if (! slider->isMouseButtonDown())
                    slider->setValue (value, juce::dontSendNotification);

                slider->updateText();
            }
        }

        te::AutomatableParameter::Ptr parameter;
        const bool isMenu;
        juce::Label label;
        std::unique_ptr<juce::Component> editor;
    };

    struct Group
    {
        juce::GroupComponent box;
        juce::OwnedArray<Item> items;
    };

    juce::OwnedArray<Group> groups;
};
} // namespace synth
