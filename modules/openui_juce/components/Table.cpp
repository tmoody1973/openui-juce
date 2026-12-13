#include "Standard.h"

// Table and Col (Milestone 4, task 5). Reference behaviour: docs/plans/research/m4-reference-behaviour.md section 10
// (OpenUI react-ui 0.20.3), and section 22 (Col's `type` is never read: it is ignored here too).
//
// COLUMN-ORIENTED. A Col holds a label and a `data` list; the Table has as many rows as the longest list, a shorter list
// gives empty cells (no diagnostic), a scalar `data` is a one-element list. The reference renders Col nothing itself and
// the Table draws every cell; here the same split holds through the "parent reads its children through an accessor" pattern
// of Lists.cpp: each Col keeps its last props and answers `TblColumnView`, the Table dynamic_casts its mounted `columns`, and
// a Col whose own props changed tells the Table (`TblHost::columnChanged`).
//
// MIXED `data`. A list may hold plain values and component elements side by side (`Col("Edit", @Each(rows, "t", Button(..)))`
// is all components; a hand-written list can mix). The reconciler delivers a slot's list to setSlotChildren as the COMPONENTS
// ONLY, in written order, with no word of the plain values between them, and it strips a slot prop out of the props, so a
// Col could not tell which row a child belongs to. `ComponentDef::slotValuesInProps` (set for Col) leaves the raw `data`
// list in the props as well, and mounts one entry per TOP-LEVEL component element of `data`, in written order, null where
// the reconciler refused one (a second reference to the same statement renders only once): the k-th entry is the k-th
// component element, so no row shifts. A nested list is not flattened: it is not a component, and its cell shows the list as
// text, the same as the reference's `String(cell)`.
//
// CELLS. A plain cell is painted by the table model. A component cell is the reconciler's live component: TableListBox
// OWNS and DELETES whatever refreshComponentForCell returns (juce_TableListBox.cpp, RowComp::update: the result goes in
// a unique_ptr with a deleter), so the model returns a TblCellHolder it creates, never the reconciler's component. The
// holder adds the component as its child and, when it is deleted or reused, only takes the child off again (a child
// removed from its parent is not deleted by it). The reconciler therefore keeps ownership, the component keeps its
// identity across re-parses and pages, and moving it between holders loses its keyboard focus (design 6.5; the
// reconciler gives it back after each pass).
//
// PAGES. `kRowsPerPage` rows at a time. The pager (previous, "n / total", next) shows only when there is more than one page.
// The page lives in the Table instance and is clamped when the row count shrinks; the table never writes state.

namespace openui::render
{
    namespace
    {
        //======================================================================
        /** What a Table reads from each of its Cols. */
        struct TblColumnView
        {
            virtual ~TblColumnView() = default;
            virtual juce::String label() const = 0;
            virtual int length() const = 0;                        // the number of cells in `data`
            virtual juce::String text (int row) const = 0;         // "" for a component cell, a missing cell or a null
            virtual juce::Component* cell (int row) const = 0;     // the live component of a component cell, or null
        };

        /** The Table around the Cols: told when one of them changed its own props. */
        struct TblHost
        {
            virtual ~TblHost() = default;
            virtual void columnChanged() = 0;
        };

        constexpr int tblHeaderHeight = 45, tblRowHeight = 45, tblCellPad = 12, tblMinColumn = 96;
        constexpr int tblPagerGap = 8, tblPagerHeight = 32, tblPagerButton = 28;
        constexpr float tblSecondaryAlpha = 0.6f, tblRadius = 8.0f;
        constexpr float tblStripeAlpha = 0.08f, tblBorderAlpha = 0.15f;   // of the text colour, so a dark or a light look both read

        /** Secondary text: the theme's `secondaryInk` under an OpenUILookAndFeel (the warm ink at 60% falls under 4.5:1 on the
            warm panel, m5-rulings.md Ruling 4); under a host look, its text colour at the reference's 60%. */
        juce::Colour tblSecondaryOf (const juce::Component& c, juce::Colour text)
        {
            if (const auto* look = dynamic_cast<const theme::OpenUILookAndFeel*> (&c.getLookAndFeel()))
                return look->tokens().secondaryInk;

            return text.withMultipliedAlpha (tblSecondaryAlpha);
        }

        //======================================================================
        class TblCol final : public RenderedComponent, public TblColumnView
        {
        public:
            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto& l = p.props["label"];
                labelText = l.isVoid() ? juce::String() : lang::toJsString (l);
                data = p.props["data"];
                componentRows.clear();

                if (const auto* list = data.getArray())
                {
                    for (int i = 0; i < list->size(); ++i)
                        if (lang::asComponent (list->getReference (i)) != nullptr)
                            componentRows.push_back (i);
                }
                else if (lang::asComponent (data) != nullptr)
                {
                    componentRows.push_back (0);
                }

                tellTable();
            }

            /** Takes the mounted cells for itself: they are put on screen by the Table's cell holders, never added here. */
            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                kids.clear();

                for (auto* c : children)
                    kids.emplace_back (c);   // nulls stay: kids[k] is the k-th component element of `data` (slotValuesInProps)

                tellTable();
            }

            void resized() override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }

            juce::String label() const override  { return labelText; }

            int length() const override
            {
                if (const auto* list = data.getArray())
                    return list->size();

                return data.isVoid() || lang::isNull (data) ? 0 : 1;
            }

            juce::String text (int row) const override
            {
                if (row < 0 || row >= length() || isComponentRow (row))
                    return {};

                if (const auto* list = data.getArray())
                    return lang::toJsString (list->getReference (row));

                return lang::toJsString (data);
            }

            juce::Component* cell (int row) const override
            {
                const auto it = std::lower_bound (componentRows.begin(), componentRows.end(), row);

                if (it == componentRows.end() || *it != row)
                    return nullptr;

                const auto ordinal = (size_t) (it - componentRows.begin());
                return ordinal < kids.size() ? kids[ordinal].getComponent() : nullptr;
            }

        private:
            bool isComponentRow (int row) const  { return std::binary_search (componentRows.begin(), componentRows.end(), row); }

            void tellTable()
            {
                if (auto* host = dynamic_cast<TblHost*> (getParentComponent()))
                    host->columnChanged();
            }

            juce::String labelText;
            juce::var data;                     // an immutable shared value: held, never changed
            std::vector<int> componentRows;     // the indexes in `data` that are component elements, ascending
            std::vector<juce::Component::SafePointer<juce::Component>> kids;
        };

        //======================================================================
        /** What TableListBox owns for a component cell: it holds the reconciler's component and never deletes it. */
        class TblCellHolder final : public juce::Component
        {
        public:
            TblCellHolder()  { setInterceptsMouseClicks (false, true); }

            ~TblCellHolder() override  { release(); }

            void show (juce::Component* c)
            {
                if (content.getComponent() != c)
                {
                    release();
                    content = c;

                    if (c != nullptr)
                        addAndMakeVisible (c);   // takes it from the holder it had before, if that is still alive
                }

                resized();
            }

            void resized() override
            {
                auto* c = content.getComponent();

                if (c == nullptr || c->getParentComponent() != this)
                    return;

                const auto room = getLocalBounds().reduced (tblCellPad, 0);
                auto* rendered = dynamic_cast<RenderedComponent*> (c);
                const auto w = rendered != nullptr ? std::min (room.getWidth(), std::max (1, rendered->getPreferredWidth (room.getWidth())))
                                                   : room.getWidth();
                const auto h = rendered != nullptr ? std::min (getHeight(), std::max (1, rendered->getPreferredHeight (w))) : getHeight();
                c->setBounds (room.getX(), (getHeight() - h) / 2, w, h);
            }

        private:
            void release()
            {
                if (content != nullptr && content->getParentComponent() == this)
                    removeChildComponent (content.getComponent());

                content = nullptr;
            }

            juce::Component::SafePointer<juce::Component> content;
        };

        //======================================================================
        constexpr int tblHeaderIconSize = 14;

        /** The header, drawn in the table's own look: body-small text in the secondary colour, a line below; for an
            EditableTable, the column type's icon before the text (`iconFor`). */
        struct TblHeaderLook final : juce::LookAndFeel_V4
        {
            /** The Table's own text colour (what findColour gives it in the Panel's look); never this look's. */
            juce::Colour text { juce::Colours::black };
            juce::Colour secondary { juce::Colours::black };   // the header's text and icons: see `tblSecondaryOf`
            std::function<juce::String (int columnId)> iconFor;   // the icon's name, or "" for none; unset for a Table

            juce::Colour shownText() const  { return secondary; }

            void drawTableHeaderBackground (juce::Graphics& g, juce::TableHeaderComponent& header) override
            {
                g.setColour (text.withAlpha (tblBorderAlpha));
                g.fillRect (0, header.getHeight() - 1, header.getWidth(), 1);
            }

            void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& name, int columnId, int width,
                                        int height, bool, bool, int) override
            {
                auto x = tblCellPad;
                const auto iconName = iconFor ? iconFor (columnId) : juce::String();

                if (iconName.isNotEmpty())
                {
                    if (auto icon = IconSet::find (iconName))
                    {
                        IconSet::tint (*icon, shownText());
                        icon->drawWithin (g, juce::Rectangle<float> ((float) x, (float) (height - tblHeaderIconSize) * 0.5f,
                                                                     (float) tblHeaderIconSize, (float) tblHeaderIconSize),
                                          juce::RectanglePlacement::centred, 1.0f);
                        x += tblHeaderIconSize + 6;
                    }
                }

                g.setColour (shownText());
                g.setFont (textFontFor (textBodySm));
                g.drawText (name, x, 0, std::max (0, width - x - tblCellPad), height - 1, juce::Justification::centredLeft, true);
            }
        };

        /** A chevron button for the pager; paints its own arrow, so no icon is needed. */
        class TblPagerButton final : public juce::Button
        {
        public:
            TblPagerButton (const juce::String& title, bool pointsRight)  : juce::Button (title), right (pointsRight)
            {
                setTitle (title);
                setTooltip (title);
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }

            void paintButton (juce::Graphics& g, bool over, bool) override
            {
                const auto c = getLocalBounds().toFloat().getCentre();
                const auto dx = right ? -2.5f : 2.5f;
                juce::Path chevron;
                chevron.startNewSubPath (c.x + dx - (right ? -3.0f : 3.0f), c.y - 6.0f);
                chevron.lineTo (c.x + dx + (right ? 3.0f : -3.0f), c.y);
                chevron.lineTo (c.x + dx - (right ? -3.0f : 3.0f), c.y + 6.0f);
                g.setColour (findColour (juce::Label::textColourId).withMultipliedAlpha (isEnabled() ? (over ? 1.0f : 0.8f) : 0.3f));
                g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

        private:
            bool right;
        };

        //======================================================================
        class TblTable final : public RenderedComponent, public TableView, public TblHost, private juce::TableListBoxModel
        {
        public:
            static constexpr int kRowsPerPage = 10;

            TblTable()
            {
                auto& header = box.getHeader();
                applyColours();
                header.setLookAndFeel (&headerLook);
                header.setPopupMenuActive (false);
                box.setHeaderHeight (tblHeaderHeight);
                box.setRowHeight (tblRowHeight);
                box.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
                box.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
                box.setMultipleSelectionEnabled (false);
                addChildComponent (box);

                for (auto* b : { &prev, &next })
                    addChildComponent (*b);

                prev.onClick = [this] { setPage (page - 1); };
                next.onClick = [this] { setPage (page + 1); };

                pageLabel.setJustificationType (juce::Justification::centred);
                pageLabel.setFont (juce::FontOptions (13.0f));
                                pageLabel.setInterceptsMouseClicks (false, false);
                addChildComponent (pageLabel);
            }

            ~TblTable() override  { box.getHeader().setLookAndFeel (nullptr); }

            void lookAndFeelChanged() override
            {
                applyColours();
                box.getHeader().repaint();
            }

            /** JUCE does not call lookAndFeelChanged when a component gets a parent, and the Panel's look is the parent's. */
            void parentHierarchyChanged() override
            {
                applyColours();
                box.getHeader().repaint();
            }

            //==================================================================
            void update (const ComponentProps&, const RenderContext&) override  { refreshAll(); }

            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                for (auto& old : cols)
                    if (old != nullptr && std::find (children.begin(), children.end(), old.getComponent()) == children.end())
                        removeChildComponent (old.getComponent());

                cols.clear();

                for (auto* c : children)
                {
                    if (c == nullptr)
                        continue;

                    if (c->getParentComponent() != this)
                        addChildComponent (c);   // a Col draws nothing; it is a child only so that it can tell its parent

                    cols.emplace_back (c);
                }

                refreshAll();
            }

            void columnChanged() override  { refreshAll(); }

            //==================================================================
            juce::StringArray headerLabels() const override
            {
                juce::StringArray out;
                const auto& header = box.getHeader();

                for (int i = 0; i < header.getNumColumns (false); ++i)
                    out.add (header.getColumnName (header.getColumnIdOfIndex (i, false)));

                return out;
            }

            int rowCount() const override  { return rows; }
            int pageCount() const override  { return pages; }
            int currentPage() const override  { return page; }

            void setPage (int wanted) override
            {
                wanted = std::clamp (wanted, 0, std::max (0, pages - 1));

                if (wanted == page)
                    return;

                page = wanted;
                settle();
            }

            bool pagerVisible() const override  { return pages > 1; }

            juce::String cellText (int row, int column) const override
            {
                const auto views = columnViews();
                return column >= 0 && (size_t) column < views.size() ? views[(size_t) column]->text (row) : juce::String();
            }

            juce::Component* cellComponent (int row, int column) const override
            {
                const auto views = columnViews();

                if (column < 0 || (size_t) column >= views.size())
                    return nullptr;

                auto* c = views[(size_t) column]->cell (row);
                return c != nullptr && box.isParentOf (c) ? c : nullptr;
            }

            juce::Component* pagerButton (bool wantNext) const override  { return wantNext ? (juce::Component*) &next : (juce::Component*) &prev; }
            juce::Component* tableBox() override  { return &box; }
            juce::String visibleCellText (int rowOnPage, int column) const override
            {
                return cellText (page * kRowsPerPage + rowOnPage, column);
            }

            juce::Colour bodyTextColour() const override  { return findColour (juce::Label::textColourId); }
            juce::Colour headerTextColour() const override  { return headerLook.shownText(); }
            juce::Colour stripeColour() const override  { return findColour (juce::Label::textColourId).withAlpha (tblStripeAlpha); }

            //==================================================================
            void paintOverChildren (juce::Graphics& g) override
            {
                if (columnCount() == 0)
                    return;

                g.setColour (findColour (juce::Label::textColourId).withAlpha (tblBorderAlpha));
                g.drawRoundedRectangle (juce::Rectangle<int> (getWidth(), tableOuterHeight()).toFloat().reduced (0.5f), tblRadius, 1.0f);
            }

            void resized() override
            {
                const auto showTable = columnCount() > 0;
                box.setVisible (showTable);

                if (! showTable)
                {
                    for (auto* c : std::initializer_list<juce::Component*> { &prev, &next, &pageLabel })
                        c->setVisible (false);

                    return;
                }

                const auto inner = std::max (0, getWidth() - 2);
                const auto n = columnCount();
                const auto scrolls = n * tblMinColumn > inner;
                box.getViewport()->setScrollBarsShown (false, scrolls);
                box.setBounds (1, 1, inner, tableHeight (scrolls));

                const auto each = std::max (tblMinColumn, inner / n);
                auto& header = box.getHeader();

                for (int i = 0; i < n; ++i)
                    header.setColumnWidth (i + 1, i + 1 == n && ! scrolls ? std::max (tblMinColumn, inner - each * (n - 1)) : each);

                const bool showPager = pagerVisible();
                prev.setVisible (showPager);
                next.setVisible (showPager);
                pageLabel.setVisible (showPager);

                if (showPager)
                {
                    const auto y = tableOuterHeight() + tblPagerGap;
                    const auto labelWidth = 64;
                    auto right = juce::Rectangle<int> (0, y, getWidth(), tblPagerHeight).removeFromRight (2 * tblPagerButton + labelWidth);
                    prev.setBounds (right.removeFromLeft (tblPagerButton).withSizeKeepingCentre (tblPagerButton, tblPagerButton));
                    next.setBounds (right.removeFromRight (tblPagerButton).withSizeKeepingCentre (tblPagerButton, tblPagerButton));
                    pageLabel.setBounds (right.withHeight (tblPagerHeight));
                }
            }

            int getPreferredHeight (int) override
            {
                if (columnCount() == 0)
                    return 0;

                return tableOuterHeight() + (pagerVisible() ? tblPagerGap + tblPagerHeight : 0);
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            /** The header's and the pager label's colours come from the Table's own (the Panel's look), never from the
                header's private look; set from `findColour` of the Table, so calling it again changes nothing. */
            void applyColours()
            {
                const auto text = findColour (juce::Label::textColourId);
                headerLook.text = text;
                headerLook.secondary = tblSecondaryOf (*this, text);
                pageLabel.setColour (juce::Label::textColourId, headerLook.secondary);
            }

            //==================================================================
            int getNumRows() override  { return std::max (0, std::min (kRowsPerPage, rows - page * kRowsPerPage)); }

            void paintRowBackground (juce::Graphics& g, int rowNumber, int width, int height, bool) override
            {
                if (rowNumber % 2 == 1)   // the reference's `tr:nth-child(even)`
                {
                    g.setColour (stripeColour());
                    g.fillRect (0, 0, width, height);
                }

                g.setColour (findColour (juce::Label::textColourId).withAlpha (tblBorderAlpha));
                g.fillRect (0, height - 1, width, 1);
            }

            void paintCell (juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool) override
            {
                const auto text = visibleCellText (rowNumber, columnId - 1);

                if (text.isEmpty())
                    return;

                g.setColour (findColour (juce::Label::textColourId));
                g.setFont (textFontFor (textBodySm));
                g.drawText (text, tblCellPad, 0, std::max (0, width - 2 * tblCellPad), height - 1, juce::Justification::centredLeft, true);
            }

            juce::Component* refreshComponentForCell (int rowNumber, int columnId, bool, juce::Component* existing) override
            {
                // TableListBox hands over ownership of `existing` and takes ownership of what is returned (see the header).
                const auto views = columnViews();
                auto* content = columnId >= 1 && (size_t) columnId <= views.size()
                                    ? views[(size_t) columnId - 1]->cell (page * kRowsPerPage + rowNumber) : nullptr;

                if (content == nullptr)
                {
                    delete existing;   // only ever a TblCellHolder, which lets go of its component before it dies
                    return nullptr;
                }

                auto* holder = dynamic_cast<TblCellHolder*> (existing);

                if (holder == nullptr)
                {
                    delete existing;
                    holder = new TblCellHolder();
                }

                holder->show (content);
                return holder;
            }

            //==================================================================
            std::vector<TblColumnView*> columnViews() const
            {
                std::vector<TblColumnView*> views;

                for (const auto& c : cols)
                    if (c != nullptr && c->getParentComponent() == this)
                        if (auto* view = dynamic_cast<TblColumnView*> (c.getComponent()))
                            views.push_back (view);

                return views;
            }

            int columnCount() const  { return (int) columnViews().size(); }

            int tableHeight (bool scrolls) const
            {
                return tblHeaderHeight + getNumRowsOnPage() * tblRowHeight + (scrolls ? box.getViewport()->getScrollBarThickness() : 0);
            }

            int getNumRowsOnPage() const  { return std::max (0, std::min (kRowsPerPage, rows - page * kRowsPerPage)); }

            /** The table with its 1 px border on all sides. */
            int tableOuterHeight() const  { return box.getBottom() + 1; }

            /** After the columns, their data or the page changed: header, row count, page, layout, cells. */
            void refreshAll()
            {
                const auto views = columnViews();
                juce::StringArray labels;
                int longest = 0;

                for (const auto* v : views)
                {
                    labels.add (v->label());
                    longest = std::max (longest, v->length());
                }

                rows = longest;
                pages = std::max (1, (rows + kRowsPerPage - 1) / kRowsPerPage);
                page = std::clamp (page, 0, pages - 1);

                if (labels != shownLabels)
                {
                    auto& header = box.getHeader();
                    header.removeAllColumns();

                    for (int i = 0; i < labels.size(); ++i)
                        header.addColumn (labels[i], i + 1, tblMinColumn, 40, -1, juce::TableHeaderComponent::visible);

                    shownLabels = labels;
                }

                settle();
            }

            /** Everything that follows the page or the row count. */
            void settle()
            {
                pageLabel.setText (juce::String (page + 1) + " / " + juce::String (pages), juce::dontSendNotification);
                prev.setEnabled (page > 0);
                next.setEnabled (page + 1 < pages);
                resized();
                box.updateContent();
                box.repaint();
                repaint();
                invalidatePreferredSize();
            }

            //==================================================================
            TblHeaderLook headerLook;   // before `box`: the header must not outlive the look and feel it uses
            juce::TableListBox box { "table", this };
            TblPagerButton prev { "Previous page", false }, next { "Next page", true };
            juce::Label pageLabel;
            std::vector<juce::Component::SafePointer<juce::Component>> cols;
            juce::StringArray shownLabels;
            int page = 0, pages = 1, rows = 0;
        };
    }

    void registerTableComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Table", { "columns" }, [] { return std::make_unique<TblTable>(); }));

        auto col = standardComponent ("Col", { "data" }, [] { return std::make_unique<TblCol>(); });
        col.slotValuesInProps = true;   // see MIXED `data` above
        registry.add (std::move (col));

        registerEditableTable (registry);   // EditableTable.cpp, included after this file
    }
}
