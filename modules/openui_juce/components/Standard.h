#pragma once

#include "../render/ComponentRegistry.h"
#include "../theme/Theme.h"
#include <optional>

namespace openui::render
{
    /** Registers the standard components that have a native control. Milestone 3 builds them in
        groups; each group is added here by a later task. Every component is registered with its
        schema and description from the vendored library (`standardComponent`), so
        `ComponentRegistry::find` matches the library a Panel is given by default. */
    void registerStandardComponents (ComponentRegistry&);

    /** The groups registerStandardComponents calls. */
    void registerLayoutComponents (ComponentRegistry&);   // Stack, Separator
    void registerTextComponents (ComponentRegistry&);     // TextContent, Label, InlineHeader, CardHeader
    void registerButtonComponents (ComponentRegistry&);   // Icon, Button, Buttons, IconButton
    void registerFormComponents (ComponentRegistry&);     // Form, FormControl
    void registerTextFieldComponents (ComponentRegistry&); // Input, TextArea, Select, SelectItem
    void registerChoiceComponents (ComponentRegistry&);    // CheckBoxGroup, RadioGroup, SwitchGroup and their items
    void registerChoiceCardComponents (ComponentRegistry&); // Chips, OptionCards and their items
    void registerSliderComponents (ComponentRegistry&);    // Slider
    void registerTextBlockComponents (ComponentRegistry&); // Text, BoldText, CodeBlock
    void registerCardComponents (ComponentRegistry&);      // Card, Callout, TextCallout, Tag, TagBlock, IconText
    void registerListComponents (ComponentRegistry&);      // ListBlock, ListItem, EntityList, Steps, StepsItem
    void registerTableComponents (ComponentRegistry&);     // Table, Col
    void registerEditableTable (ComponentRegistry&);       // EditableTable
    void registerDisclosureComponents (ComponentRegistry&); // Tabs, TabItem, Accordion, AccordionItem
    void registerCarouselComponent (ComponentRegistry&);    // Carousel
    void registerModalComponent (ComponentRegistry&);       // Modal
    void registerImageComponents (ComponentRegistry&);      // Image, ImageBlock, ImageGallery, ImageText, ImageTextLarge

    /** One function per Milestone 5 family. Each lives in its family's umbrella file (charts/Charts.cpp,
        markdown/Markdown.cpp, cards/DateMetricsCards.cpp), which #includes that family's own .cpp files, so a track adds
        files under its own folder and calls only here. registerStandardComponents calls each exactly once, in this order. */
    void registerCharts (ComponentRegistry&);              // the chart family
    void registerMarkdown (ComponentRegistry&);            // MarkDownRenderer
    void registerDateMetricsCards (ComponentRegistry&);    // DatePicker, metrics, the composite card families

    /** Implemented by Callout, TextCallout and Tag: the colour that tells their variant apart (a banner's border,
        a tag's fill). Lets a test, or a host that restyles the card family, read it without painting. */
    struct AccentColoured
    {
        virtual ~AccentColoured() = default;
        virtual juce::Colour accentColour() const = 0;
    };

    /** Implemented by ListItem and StepsItem: the marker at the start of their row (the number, or nothing for a
        list of images) and where it sits in the item's own coordinates. Lets a test, or a snapshot, read it. */
    struct RowMarker
    {
        virtual ~RowMarker() = default;
        virtual juce::String markerText() const = 0;
        virtual juce::Rectangle<int> markerBounds() const = 0;
    };

    /** Implemented by a control that draws its own text in `paint()` (so a test cannot read the colour from a Label): the
        colour the text is painted in now, with the look and any fade applied, or none when it paints no text now. The
        ground is whatever the control paints under that text, which a test reads from a snapshot. */
    struct InkProbe
    {
        virtual ~InkProbe() = default;
        virtual std::optional<juce::Colour> paintedInk() const = 0;

        /** True when the reference fades this text on purpose (a placeholder): the sweep holds it to 3:1, not 4.5:1. */
        virtual bool isSecondary() const  { return false; }

        /** True for a control whose text is in child Labels or an editor (a text block, a CodeBlock): a sweep reads those
            children, so it must not also measure this probe as a control painting its own text on its own ground. */
        virtual bool textInChildren() const  { return false; }
    };

    /** Implemented by Table: what it shows and which page, so a test, or the stillness check, can read and drive it
        without painting. Pages are 0-BASED (`currentPage()` is 0 on the first page, `setPage (pageCount() - 1)` is the last,
        and the pager shows `currentPage() + 1`). Rows are numbered over the whole table (not the page); `cellComponent` is the live component
        a component cell holds, or null (a plain cell, or a row that is not on the visible page). */
    struct TableView
    {
        virtual ~TableView() = default;
        virtual juce::StringArray headerLabels() const = 0;
        virtual int rowCount() const = 0;
        virtual int pageCount() const = 0;
        virtual int currentPage() const = 0;
        virtual void setPage (int page) = 0;
        virtual bool pagerVisible() const = 0;
        virtual juce::String cellText (int row, int column) const = 0;
        virtual juce::Component* cellComponent (int row, int column) const = 0;
        virtual juce::Component* pagerButton (bool next) const = 0;
        virtual juce::Component* tableBox() = 0;
        virtual juce::String visibleCellText (int rowOnPage, int column) const = 0;   // what the visible page shows in that cell
        virtual juce::Colour bodyTextColour() const = 0;     // as painted in a body cell
        virtual juce::Colour headerTextColour() const = 0;   // as painted in the header (with its secondary alpha)
        virtual juce::Colour stripeColour() const = 0;       // the fill of every other body row
    };


    /** Implemented by EditableTable: what it shows and the gestures a person makes, so a test, or the stillness check, can
        read and drive it without a mouse. `clickCell` is a click on a cell (the first selects, a second on the selected
        cell edits; a Select cell's popup is not opened); `pressKey` is a key pressed while the table, not an editor, has the
        focus. Rows and columns are 0-based; `selectedCell()` is (column, row), or (-1, -1) for none. `cellEditor` and
        `cellCombo` are the live editor of the cell being edited, or null. */
    struct EditableTableView
    {
        virtual ~EditableTableView() = default;
        virtual juce::StringArray headerLabels() const = 0;
        virtual int rowCount() const = 0;
        virtual juce::String cellText (int row, int column) const = 0;   // as shown (a Select cell shows its option's label)
        virtual bool urlWarning (int row, int column) const = 0;         // a URL cell whose text is not a valid URL
        virtual juce::Component* urlMark (int row, int column) = 0;      // that cell's warning mark (a tooltip client), or null
        virtual juce::String headerIconName (int column) const = 0;      // the Lucide icon of the column's type
        virtual bool linkClick (int row, int column) = 0;                // a click on a link's text: opens a valid http(s) URL, else false
        virtual void setUrlLauncher (std::function<void (const juce::String&)>) = 0;   // what opens a link (default: the browser)
        virtual juce::Button* scrollButton (bool right) = 0;             // the chevrons shown while the columns overflow
        virtual int scrollX() const = 0;
        virtual void clickCell (int row, int column) = 0;
        virtual bool pressKey (const juce::KeyPress&) = 0;
        virtual juce::Point<int> selectedCell() const = 0;
        virtual bool isEditing() const = 0;
        virtual juce::TextEditor* cellEditor() = 0;
        virtual juce::ComboBox* cellCombo() = 0;
        virtual int changedCells() const = 0;
        virtual juce::String changesText() const = 0;                    // "<n> changes made", or "" while the bar is hidden
        virtual juce::Button* resetButton() = 0;
        virtual juce::Button* saveButton() = 0;
    };

    /** Implemented by Tabs and Accordion: the items they show and a click on a trigger, so a test, or the stillness check,
        can read and drive them without a mouse. Indexes are 0-based over the items SHOWN (a TabItem without a `value` is
        not shown). `openIndex()` is the active tab, or the open accordion item (-1 when every item is closed).
        `clickTrigger` runs exactly what a click on that trigger runs (it counts as the person's own choice). */
    struct DisclosureView
    {
        virtual ~DisclosureView() = default;
        virtual juce::StringArray triggerLabels() const = 0;
        virtual int openIndex() const = 0;
        virtual void clickTrigger (int index) = 0;
        virtual juce::Button* triggerButton (int index) = 0;   // the trigger itself, or null
    };

    /** Implemented by Carousel, so tests and tools can read and drive it without a mouse. The position is an INDEX into the
        current children (0-based), kept in the instance; `showNext` and `showPrevious` run exactly what a click on the
        buttons runs. `viewPositionX` is the viewport's left edge. */
    struct CarouselView
    {
        virtual ~CarouselView() = default;
        virtual int currentIndex() const = 0;
        virtual int pageCount() const = 0;
        virtual void showNext() = 0;
        virtual void showPrevious() = 0;
        virtual juce::Button* pagerButton (bool next) = 0;
        virtual int viewPositionX() const = 0;
        virtual int pageWidth() const = 0;
    };

    /** Implemented by Modal: its card (title, close button, children), which it shows in the Panel's OverlayHost while
        open and keeps off screen while closed, so a test, or the stillness check, can find and drive it. */
    struct ModalView
    {
        virtual ~ModalView() = default;
        virtual juce::Component& modalContent() = 0;
        virtual juce::Button& closeButton() = 0;
    };

    /** Implemented by the image components: whether a loaded image is drawn now (false: the placeholder, or nothing). */
    struct ImageShown
    {
        virtual ~ImageShown() = default;
        virtual bool showsImage() const = 0;
    };

    /** Implemented by ImageGallery: its grid tiles and its full-size preview, which it shows in the Panel's OverlayHost, so a
        test, or the stillness check, can read and drive them without a mouse. Indexes are 0-based over `images`. */
    struct ImageGalleryView
    {
        virtual ~ImageGalleryView() = default;
        virtual int tileCount() const = 0;                 // the tiles in the grid (at most 5)
        virtual juce::Button* tile (int index) = 0;        // a tile, or null; a click opens the preview at it
        virtual juce::Button* showAllButton() = 0;         // shown when there are more than 5 images
        virtual juce::Component& previewContent() = 0;     // the card the overlay shows
        virtual bool previewOpen() const = 0;
        virtual int previewIndex() const = 0;
        virtual juce::Button& previewButton (bool next) = 0;
        virtual bool previewShowsImage() const = 0;
    };

    /** Implemented by Callout: the delay before a callout bound to a `visible` variable writes false to it
        (3000 ms, the reference's). Tests shorten it; changing it restarts a running countdown. */
    struct CalloutControl
    {
        virtual ~CalloutControl() = default;
        virtual void setDismissDelayMs (int milliseconds) = 0;
    };

    /** A form field as the FormControl around it sees it (design 6.8): its error ("" for none) and
        whether its rules make it required (the label's asterisk). */
    struct FormFieldStatus
    {
        virtual ~FormFieldStatus() = default;
        virtual juce::String fieldError() const = 0;
        virtual bool fieldRequired() const = 0;
    };

    /** A FormControl: told when the field inside it changes its error or required flag. The field
        finds it with findParentComponentOfClass; the FormControl also reads the field when mounted. */
    struct FormFieldObserver
    {
        virtual ~FormFieldObserver() = default;
        virtual void fieldStatusChanged() = 0;
    };

    /** A standard component's definition: schema and description straight from the vendored library. */
    inline ComponentDef standardComponent (const juce::String& name, juce::StringArray slots,
                                           std::function<std::unique_ptr<RenderedComponent>()> create)
    {
        return { name, ComponentRegistry::standardSchema (name), ComponentRegistry::standardDescription (name),
                 std::move (slots), std::move (create) };
    }
}
