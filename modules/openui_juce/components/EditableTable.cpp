#include "Standard.h"
#include "Shared.h"

// EditableTable (Milestone 4, task 6). Reference behaviour: docs/plans/research/m4-reference-behaviour.md section 11
// (OpenUI react-ui 0.20.3). Included after Table.cpp and EditableTableCells.cpp: it shares the Table's cell metrics and
// pager button, and the cell helpers (Et...) of the second.
//
// A SPREADSHEET GRID over juce::TableListBox: cells are painted by the model, and ONE overlay (a TextEditor, or a ComboBox
// for a Select column) sits over the cell being edited, so a re-parse never touches a widget per cell. The overlay and the
// URL warning marks live in the list's content component, so they scroll with the cells. When the columns are wider than the
// table, two chevron buttons scroll it by 120 px (the reference's scroll buttons).
//
// VALUES ARE POSITIONAL: `values[i]` belongs to `columns[i]`; a missing one is an empty cell.
//
// KEYS. A click selects; a second click on the selected cell, Enter, F2 or a printable key edits (the printable key
// replaces the content). A click on the text of a valid http(s) link opens it instead. Enter commits and selects the cell
// below; Tab / Shift-Tab commit and select the next / previous cell; Escape cancels; the arrows move the selection; leaving
// the table commits an edit and clears the selection.
//
// STATE. Edits live in the table (`cur`) against a baseline (`base`); a cell is changed when the two differ. The baseline
// follows the incoming rows (the stored field, else `data`), so while the stream is arriving the baseline is simply the
// rows that have arrived, and "taken when streaming ends" holds without a separate snapshot. A row that arrives again keeps
// the person's edits cell by cell (etMergeRows), so a re-parse never undoes typing. Nothing is written until Save Changes:
// the rows go to the form field named by the table (form `name`, field `name`, as the reference), then the "Save Changes"
// action fires with the table's name, then the baseline becomes the saved rows. While the table's statement is still open
// (R11 rule 2) a Save is held and runs once, after the statement closes.
//
// DATE CELLS (`date-single`) open the DatePicker's calendar (cards/Calendar.h) from Return, F2 or a click; a pick sets the cell and ends the edit, Escape cancels (m5-rulings-cards.md Ruling 6).

namespace openui::render
{
    namespace
    {
        class EtTable final : public RenderedComponent, public EditableTableView, public InkProbe, private juce::TableListBoxModel,
                              private juce::ScrollBar::Listener
        {
        public:
            EtTable()
            {
                setWantsKeyboardFocus (true);
                auto& header = box.getHeader();
                header.setLookAndFeel (&headerLook);
                header.setPopupMenuActive (false);
                headerLook.iconFor = [this] (int id) { return id >= 1 && (size_t) id <= columns.size() ? etIconName (columns[(size_t) id - 1].type) : juce::String(); };
                box.setHeaderHeight (tblHeaderHeight);
                box.setRowHeight (tblRowHeight);
                box.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
                box.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
                box.setMultipleSelectionEnabled (false);
                box.setWantsKeyboardFocus (false);
                box.getViewport()->setScrollBarsShown (false, false, false, true);   // the chevron buttons scroll; the wheel still does
                box.getViewport()->getHorizontalScrollBar().addListener (this);
                addChildComponent (box);

                auto* content = box.getViewport()->getViewedComponent();
                editor.setMultiLine (false);
                editor.setFont (textFontFor (textBodySm));
                editor.onKey = [this] (const juce::KeyPress& k) { return editorKey (k); };
                editor.setVisible (false);
                combo.setVisible (false);
                combo.setTextWhenNothingSelected ("Select an option");
                popupWatch.tick = [this] { popupGone(); };
                combo.onChange = [this] { picked(); };
                outsideClicks.onDown = [this] (juce::Component* c) { clickedSomewhere (c); };
                content->addChildComponent (editor);
                content->addChildComponent (combo);

                changes.setInterceptsMouseClicks (false, false);
                reset.setButtonText ("Reset");
                save.setButtonText ("Save Changes");
                reset.onClick = [this] { resetAll(); };
                save.onClick = [this] { requestSave(); };
                scrollLeft.onClick = [this] { scrollBy (-etScrollStep); };
                scrollRight.onClick = [this] { scrollBy (etScrollStep); };

                for (auto* c : std::initializer_list<juce::Component*> { &changes, &reset, &save, &scrollLeft, &scrollRight })
                    addChildComponent (c);

                applyColours();
            }

            ~EtTable() override
            {
                datePopover.close (services);   // its callbacks reach this table
                outsideClicks.stop();   // first, whatever the member order (ledger 137): no mouse-down reaches a member going away
                box.getViewport()->getHorizontalScrollBar().removeListener (this);
                box.getHeader().setLookAndFeel (nullptr);
            }

            void lookAndFeelChanged() override       { applyColours(); box.getHeader().repaint(); }
            void parentHierarchyChanged() override   { applyColours(); box.getHeader().repaint(); }

            //==================================================================
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                runtime = ctx.runtime;   services = ctx.services;
                name = lang::toJsString (p.props["name"]);
                const auto wasOpen = std::exchange (statementOpen, ctx.statementOpen);
                columns = etParseColumns (p.props["columns"]);

                // Initial rows are the stored field's, else `data`; nothing is read under a half-written name (m3-rulings.md Ruling 24a).
                auto incoming = p.props["data"];

                if (! statementOpen && runtime != nullptr && name.isNotEmpty())
                {
                    const auto stored = fieldStoredValue (*runtime, name, name);

                    if (stored.isArray())
                        incoming = stored;
                }

                const auto key = juce::JSON::toString (incoming, true);

                if (key != lastIncoming)
                {
                    lastIncoming = key;
                    rows = etMergeRows (rows, incoming);

                    if (selRow >= (int) rows.size())
                    {
                        finishEdit (false);
                        selRow = selColumn = -1;
                    }
                }

                refreshAll();

                if (wasOpen && ! statementOpen && saveHeld)
                {
                    saveHeld = false;
                    afterPass (*this, [this] { doSave(); });
                }
            }

            std::optional<juce::Colour> paintedInk() const override
            {
                return columns.empty() ? std::nullopt : std::optional<juce::Colour> (findColour (juce::Label::textColourId));
            }

            //==================================================================
            juce::StringArray headerLabels() const override
            {
                juce::StringArray out;

                for (const auto& c : columns)
                    out.add (c.header);

                return out;
            }

            juce::String headerIconName (int column) const override
            {
                return column >= 0 && (size_t) column < columns.size() ? etIconName (columns[(size_t) column].type) : juce::String();
            }

            int rowCount() const override  { return (int) rows.size(); }
            juce::String cellText (int row, int column) const override  { return validCell (row, column) ? etShownText (rows[(size_t) row], columns[(size_t) column], column) : juce::String(); }
            bool urlWarning (int row, int column) const override  { return validCell (row, column) && warns (row, column); }
            juce::Component* urlMark (int row, int column) override
            {
                for (size_t i = 0; i < markCells.size(); ++i)
                    if (markCells[i] == juce::Point<int> (column, row))
                        return marks[i].get();

                return nullptr;
            }

            void clickCell (int row, int column) override  { click (row, column, false); }

            bool linkClick (int row, int column) override
            {
                if (! validCell (row, column) || columns[(size_t) column].type != "url" || ! etIsWebUrl (etText (etCellVar (rows[(size_t) row], column))))
                    return false;

                select (row, column);
                const auto url = etText (etCellVar (rows[(size_t) row], column)).trim();

                if (openUrl)
                    openUrl (url);
                else
                    juce::URL (url).launchInDefaultBrowser();

                return true;
            }

            void setUrlLauncher (std::function<void (const juce::String&)> f) override  { openUrl = std::move (f); }
            bool pressKey (const juce::KeyPress& key) override  { return keyPressed (key); }
            juce::Point<int> selectedCell() const override  { return { selColumn, selRow }; }
            bool isEditing() const override  { return editing; }
            juce::TextEditor* cellEditor() override  { return editing && editor.isVisible() ? &editor : nullptr; }
            juce::ComboBox* cellCombo() override  { return editing && combo.isVisible() ? &combo : nullptr; }
            int changedCells() const override  { return changedCount(); }
            juce::String changesText() const override  { return barShown() ? changes.getText() : juce::String(); }
            juce::Button* resetButton() override  { return &reset; }
            juce::Button* saveButton() override  { return &save; }
            juce::Button* scrollButton (bool right) override  { return right ? (juce::Button*) &scrollRight : (juce::Button*) &scrollLeft; }
            int scrollX() const override  { return box.getViewport()->getViewPositionX(); }

            //==================================================================
            bool keyPressed (const juce::KeyPress& key) override
            {
                if (editing && combo.isVisible())
                {
                    if (! key.isKeyCode (juce::KeyPress::escapeKey))
                        return false;   // the ComboBox's own keys

                    combo.hidePopup();   // Escape reaches the table here, not the menu, when the combo is the focused component
                    finishEdit (false);
                    return true;
                }

                if (! validCell (selRow, selColumn))
                    return false;

                if (key.isKeyCode (juce::KeyPress::upKey))     return move (-1, 0), true;
                if (key.isKeyCode (juce::KeyPress::downKey))   return move (1, 0), true;
                if (key.isKeyCode (juce::KeyPress::leftKey))   return move (0, -1), true;
                if (key.isKeyCode (juce::KeyPress::rightKey))  return move (0, 1), true;

                if (key.isKeyCode (juce::KeyPress::tabKey))
                    return move (0, key.getModifiers().isShiftDown() ? -1 : 1);   // false at the ends: focus moves on

                if (key.isKeyCode (juce::KeyPress::returnKey) || key.isKeyCode (juce::KeyPress::F2Key))
                    return startEdit (selRow, selColumn, {}, true), true;

                const auto ch = key.getTextCharacter();

                if (ch >= ' ' && ch != 127 && ! key.getModifiers().isCommandDown() && ! key.getModifiers().isCtrlDown()
                    && columns[(size_t) selColumn].type != "select")
                {
                    startEdit (selRow, selColumn, juce::String::charToString (ch), false);
                    return true;
                }

                return false;
            }

            void focusOfChildComponentChanged (FocusChangeType) override
            {
                if (hasKeyboardFocus (true) || datePopover.isOpen() || (editing && combo.isVisible()))   // a Select cell's popup takes the focus on purpose
                    return;

                if (auto* peer = getPeer())
                    if (! peer->isFocused())
                        return;   // the window was deactivated (another app came forward): the table is still where the person left it

                leave();
            }

            /** A mouse-down outside the table, its editor and its open pop-up (in the window, not the table) leaves the table. */
            void clickedSomewhere (juce::Component* c)
            {
                if ((! editing && selRow < 0) || c == nullptr || c == this || isParentOf (c) || datePopover.isOpen())   // the calendar's clicks are the host's: its scrim dismisses
                    return;

                if (auto* menu = juce::Component::getCurrentlyModalComponent(); combo.isPopupActive() && menu != nullptr && (menu == c || menu->isParentOf (c)))
                    return;

                leave();
            }

            void leave()   // blur commits; leaving the table clears the selection
            {
                combo.hidePopup();
                finishEdit (true);
                selRow = selColumn = -1;
                box.repaint();
            }

            //==================================================================
            void paintOverChildren (juce::Graphics& g) override
            {
                if (columns.empty())
                    return;

                g.setColour (findColour (juce::Label::textColourId).withAlpha (tblBorderAlpha));
                g.drawRoundedRectangle (juce::Rectangle<int> (getWidth(), tableOuterHeight()).toFloat().reduced (0.5f), tblRadius, 1.0f);
            }

            void resized() override
            {
                const auto show = ! columns.empty();
                box.setVisible (show);

                if (! show)
                {
                    for (auto* c : std::initializer_list<juce::Component*> { &changes, &reset, &save, &scrollLeft, &scrollRight })
                        c->setVisible (false);

                    return;
                }

                const auto inner = std::max (0, getWidth() - 2);
                const auto scrolls = etTotalWidth (columns) > inner;
                box.setBounds (1, 1, inner, tableHeight());
                layoutColumns (inner, scrolls);
                auto y = tableOuterHeight();

                scrollLeft.setVisible (scrolls);
                scrollRight.setVisible (scrolls);

                if (scrolls)
                {
                    auto strip = juce::Rectangle<int> (0, y + tblPagerGap, getWidth(), tblPagerHeight);
                    scrollRight.setBounds (strip.removeFromRight (tblPagerButton).withSizeKeepingCentre (tblPagerButton, tblPagerButton));
                    scrollLeft.setBounds (strip.removeFromRight (tblPagerButton).withSizeKeepingCentre (tblPagerButton, tblPagerButton));
                    y += tblPagerGap + tblPagerHeight;
                    updateScrollButtons();
                }

                const auto bar = barShown();
                changes.setVisible (bar);
                reset.setVisible (bar);
                save.setVisible (bar);

                if (bar)
                {
                    auto area = juce::Rectangle<int> (0, y + etBarGap, getWidth(), etBarHeight);
                    save.setBounds (area.removeFromRight (130));
                    area.removeFromRight (8);
                    reset.setBounds (area.removeFromRight (80));
                    changes.setBounds (area);
                }

                positionOverlay();
                syncMarks();
            }

            int getPreferredHeight (int width) override
            {
                if (columns.empty())
                    return 0;

                const auto scrolls = etTotalWidth (columns) > std::max (0, width - 2);
                return 2 + tableHeight() + (scrolls ? tblPagerGap + tblPagerHeight : 0) + (barShown() ? etBarGap + etBarHeight : 0);
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            //==================================================================
            void applyColours()
            {
                headerLook.text = findColour (juce::Label::textColourId);
                headerLook.secondary = theme::secondaryInkOf (*this);
            }

            bool validCell (int row, int column) const
            {
                return row >= 0 && row < (int) rows.size() && column >= 0 && column < (int) columns.size();
            }

            bool warns (int row, int column) const
            {
                const auto text = etText (etCellVar (rows[(size_t) row], column));
                return columns[(size_t) column].type == "url" && text.isNotEmpty() && ! etIsValidUrl (text);
            }

            int changedCount() const
            {
                int n = 0;

                for (int r = 0; r < (int) rows.size(); ++r)
                    for (int c = 0; c < (int) columns.size(); ++c)
                        n += etChanged (rows[(size_t) r], c) ? 1 : 0;

                return n;
            }

            void setCell (int row, int column, const juce::var& value)
            {
                auto& cur = rows[(size_t) row].cur;

                if (cur.size() <= (size_t) column)
                    cur.resize ((size_t) column + 1);

                cur[(size_t) column] = value;
            }

            //==================================================================
            void select (int row, int column)
            {
                selRow = row;
                selColumn = column;
                box.repaint();
            }

            bool move (int dRow, int dColumn)
            {
                const auto r = std::clamp (selRow + dRow, 0, std::max (0, (int) rows.size() - 1));
                const auto c = std::clamp (selColumn + dColumn, 0, std::max (0, (int) columns.size() - 1));
                const auto moved = r != selRow || c != selColumn;
                select (r, c);
                return moved;
            }

            void click (int row, int column, bool openPopup)
            {
                if (! validCell (row, column))
                    return;

                if (editing && (row != editRow || column != editColumn))
                    finishEdit (true);

                if (row == selRow && column == selColumn)
                    startEdit (row, column, {}, openPopup);
                else
                    select (row, column);
            }

            /** `replace` is typed text that replaces the content; empty starts from the cell's own text. */
            void startEdit (int row, int column, const juce::String& replace, bool openPopup)
            {
                if (! validCell (row, column))
                    return;

                if (editing)
                    finishEdit (true);

                select (row, column);
                editing = true;
                editRow = row;
                editColumn = column;
                const auto& col = columns[(size_t) column];

                if (col.type == "select")
                {
                    combo.clear (juce::dontSendNotification);

                    for (size_t i = 0; i < col.options.size(); ++i)
                        combo.addItem (col.options[i].label, (int) i + 1);

                    const auto current = etText (etCellVar (rows[(size_t) row], column));

                    for (size_t i = 0; i < col.options.size(); ++i)
                        if (col.options[i].value == current)
                            combo.setSelectedId ((int) i + 1, juce::dontSendNotification);

                    positionOverlay();
                    combo.setVisible (true);
                    etFocus (combo);

                    if (openPopup && combo.isShowing())
                    {
                        combo.showPopup();
                        popupWatch.startTimer (40);
                    }
                }
                else
                {
                    editor.setText (replace.isNotEmpty() ? replace : etText (etCellVar (rows[(size_t) row], column)), false);
                    editor.moveCaretToEnd();
                    positionOverlay();
                    editor.setVisible (true);
                    etFocus (editor);

                    if (openPopup && col.type == "date-single")
                        datePopover.open (services, *this, editor, editor.getText(), [this] (const juce::String& iso) { if (validCell (editRow, editColumn)) setCell (editRow, editColumn, juce::var (iso)); finishEdit (false); }, [this] { finishEdit (false); etFocus (*this); });
                }
            }

            /** Ends the edit; `commit` keeps a text editor's content (a Select cell saved when it was chosen). */
            void finishEdit (bool commit)
            {
                if (! editing)
                    return;

                editing = false;   // first: handing focus on makes the editor's focus-lost run, and it must find nothing to end

                if (commit && ! combo.isVisible() && validCell (editRow, editColumn))
                    setCell (editRow, editColumn, etParse (columns[(size_t) editColumn].type, editor.getText()));

                if (editor.hasKeyboardFocus (false) || combo.hasKeyboardFocus (false) || datePopover.isOpen())
                    etFocus (*this);   // before hiding: a hidden component with focus would hand it to nobody

                editor.setVisible (false);
                combo.setVisible (false);   datePopover.close (services);
                box.repaint();
                refreshBar();
                syncMarks();
            }

            /** The pop-up closed without a choice (Escape, a click elsewhere): JUCE gives a ComboBox no callback for that. */
            void popupGone()
            {
                if (combo.isPopupActive())
                    return;

                popupWatch.stopTimer();

                if (editing && combo.isVisible())
                    finishEdit (false);
            }

            void picked()
            {
                const auto id = combo.getSelectedId();

                if (! editing || ! combo.isVisible() || ! validCell (editRow, editColumn))
                    return;

                const auto& col = columns[(size_t) editColumn];

                if (id < 1 || (size_t) id > col.options.size())
                    return;

                setCell (editRow, editColumn, juce::var (col.options[(size_t) id - 1].value));
                finishEdit (false);
            }

            bool editorKey (const juce::KeyPress& key)
            {
                if (! editing)
                    return false;

                if (key.isKeyCode (juce::KeyPress::escapeKey))
                {
                    finishEdit (false);
                    return true;
                }

                if (key.isKeyCode (juce::KeyPress::returnKey))
                {
                    finishEdit (true);
                    move (1, 0);
                    return true;
                }

                if (key.isKeyCode (juce::KeyPress::tabKey))
                {
                    finishEdit (true);
                    move (0, key.getModifiers().isShiftDown() ? -1 : 1);
                    return true;
                }

                return false;
            }

            //==================================================================
            void resetAll()
            {
                finishEdit (false);
                saveHeld = false;   // a Save held for the open statement is of the edits Reset just took back

                for (auto& r : rows)
                    r.cur = r.base;

                box.repaint();
                refreshBar();
                syncMarks();
            }

            void requestSave()
            {
                finishEdit (true);

                if (statementOpen)
                    saveHeld = true;   // m3-rulings.md Ruling 24: no name is final yet; update() runs it once the statement closes
                else
                    doSave();
            }

            /** Writes the rows, fires "Save Changes", and makes the saved rows the baseline. Touches nothing after the
                runtime calls: they may end in the destruction of this component. */
            void doSave()
            {
                juce::Array<juce::var> out;

                for (const auto& r : rows)
                {
                    juce::Array<juce::var> values;

                    for (size_t c = 0; c < columns.size(); ++c)
                        values.add (c < r.cur.size() && ! r.cur[c].isVoid() ? r.cur[c] : juce::var (juce::String()));

                    auto* row = new juce::DynamicObject();
                    row->setProperty ("id", r.id);
                    row->setProperty ("values", juce::var (values));
                    out.add (juce::var (row));
                }

                for (auto& r : rows)
                    r.base = r.cur;

                const auto rowsVar = juce::var (out);
                lastIncoming = juce::JSON::toString (rowsVar, true);   // what the field will hold: not news to this table
                box.repaint();
                refreshBar();
                auto* rt = runtime;
                const auto n = name;

                if (rt == nullptr)
                    return;

                if (n.isNotEmpty())
                    rt->setPlainField (n, n, "EditableTable", rowsVar);

                rt->trigger ("Save Changes", n, juce::var());
            }

            //==================================================================
            bool barShown() const  { return changedCount() > 0; }

            void refreshBar()
            {
                const auto n = changedCount();
                changes.setText (juce::String (n) + " changes made", juce::dontSendNotification);

                if ((n > 0) != shownBar)
                {
                    shownBar = n > 0;
                    resized();
                    invalidatePreferredSize();
                }
            }

            int tableHeight() const  { return tblHeaderHeight + (int) rows.size() * tblRowHeight; }
            int tableOuterHeight() const  { return box.getBottom() + 1; }

            /** The widths as written; a table narrower than its container shares the spare room out. */
            void layoutColumns (int inner, bool scrolls)
            {
                auto& header = box.getHeader();
                const auto n = (int) columns.size();
                const auto spare = scrolls ? 0 : (inner - etTotalWidth (columns)) / std::max (1, n);
                int used = 0;

                for (int i = 0; i < n; ++i)
                {
                    const auto w = i + 1 == n && ! scrolls ? std::max (etMinWidth, inner - used) : columns[(size_t) i].width + spare;
                    header.setColumnWidth (i + 1, w);
                    used += w;
                }
            }

            void positionOverlay()
            {
                if (! editing || ! validCell (editRow, editColumn))
                    return;

                const auto r = cellInContent (editColumn, editRow).reduced (1);
                editor.setBounds (r);
                combo.setBounds (r);
                editor.toFront (false);   // rows made after this component are added over it
                combo.toFront (false);
            }

            /** A cell's place in the list's content component. JUCE's getCellPosition (…, false) still adds the header's height. */
            juce::Rectangle<int> cellInContent (int column, int row) const
            {
                return box.getCellPosition (column + 1, row, false).translated (0, -box.getViewport()->getY());
            }

            /** One mark per URL cell that is not a valid URL, over the right end of its cell. */
            void syncMarks()
            {
                markCells.clear();

                for (int r = 0; r < (int) rows.size(); ++r)
                    for (int c = 0; c < (int) columns.size(); ++c)
                        if (warns (r, c))
                            markCells.emplace_back (c, r);

                auto* content = box.getViewport()->getViewedComponent();

                while (marks.size() > markCells.size())
                    marks.pop_back();

                while (marks.size() < markCells.size())
                {
                    marks.push_back (std::make_unique<EtMark>());
                    content->addAndMakeVisible (*marks.back());
                }

                for (size_t i = 0; i < marks.size(); ++i)
                {
                    const auto cell = cellInContent (markCells[i].x, markCells[i].y);
                    const auto row = markCells[i].y, column = markCells[i].x;
                    marks[i]->setBounds (juce::Rectangle<int> (etMarkSize, etMarkSize).withCentre ({ cell.getRight() - tblCellPad - etMarkSize / 2, cell.getCentreY() }));
                    marks[i]->onClick = [this, row, column] { click (row, column, true); };
                    marks[i]->toFront (false);
                }
            }

            void scrollBy (int dx)
            {
                auto* vp = box.getViewport();
                const auto most = std::max (0, vp->getViewedComponent()->getWidth() - vp->getViewWidth());
                vp->setViewPosition (std::clamp (vp->getViewPositionX() + dx, 0, most), vp->getViewPositionY());
                updateScrollButtons();
            }

            void updateScrollButtons()
            {
                auto* vp = box.getViewport();
                scrollLeft.setEnabled (vp->getViewPositionX() > 0);
                scrollRight.setEnabled (vp->getViewPositionX() < vp->getViewedComponent()->getWidth() - vp->getViewWidth());
            }

            void scrollBarMoved (juce::ScrollBar*, double) override  { updateScrollButtons(); }

            void refreshAll()
            {
                juce::String signature;

                for (const auto& c : columns)
                    signature << c.type << "|" << c.header << "|" << c.width << ";";

                if (signature != shownSignature)
                {
                    auto& header = box.getHeader();
                    header.removeAllColumns();

                    for (size_t i = 0; i < columns.size(); ++i)
                        header.addColumn (columns[i].header, (int) i + 1, columns[i].width, etMinWidth, -1, juce::TableHeaderComponent::visible);

                    shownSignature = signature;
                }

                const auto changed = (int) rows.size() != shownRows || signature != lastSignature;
                shownRows = (int) rows.size();
                lastSignature = signature;
                refreshBar();
                resized();
                box.updateContent();
                syncMarks();   // rows made by the update sit over the marks otherwise
                positionOverlay();
                box.repaint();

                if (changed)
                    invalidatePreferredSize();
            }

            //==================================================================
            int getNumRows() override  { return (int) rows.size(); }

            void paintRowBackground (juce::Graphics& g, int rowNumber, int width, int height, bool) override
            {
                if (rowNumber % 2 == 1)
                {
                    g.setColour (findColour (juce::Label::textColourId).withAlpha (tblStripeAlpha));
                    g.fillRect (0, 0, width, height);
                }

                g.setColour (findColour (juce::Label::textColourId).withAlpha (tblBorderAlpha));
                g.fillRect (0, height - 1, width, 1);
            }

            void paintCell (juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool) override
            {
                const auto column = columnId - 1;

                if (validCell (rowNumber, column))
                    etPaintCell (g, rows[(size_t) rowNumber], columns[(size_t) column], column, findColour (juce::Label::textColourId),
                                 theme::secondaryInkOf (*this), findColour (juce::TextEditor::focusedOutlineColourId), width, height, warns (rowNumber, column),
                                 rowNumber == selRow && column == selColumn, findColour (juce::TextEditor::focusedOutlineColourId));
            }

            void cellClicked (int rowNumber, int columnId, const juce::MouseEvent& e) override
            {
                const auto column = columnId - 1;
                etFocus (*this);
                const auto x = e.x - box.getHeader().getColumnPosition (box.getHeader().getIndexOfColumnId (columnId, true)).getX();   // `e` is relative to the row

                if (validCell (rowNumber, column) && columns[(size_t) column].type == "url" && x >= tblCellPad
                    && (float) x <= (float) tblCellPad + etTextWidth (cellText (rowNumber, column)) && linkClick (rowNumber, column))
                    return;

                click (rowNumber, column, true);
            }

            TblHeaderLook headerLook;   // before `box`: the header must not outlive the look and feel it uses
            juce::TableListBox box { "editable table", this };
            EtEditor editor;
            juce::ComboBox combo;
            EtTicker popupWatch;
            juce::Label changes;
            juce::TextButton reset, save;
            TblPagerButton scrollLeft { "Scroll left", false }, scrollRight { "Scroll right", true };
            std::vector<std::unique_ptr<EtMark>> marks;
            std::vector<juce::Point<int>> markCells;   // (column, row) of each mark
            std::function<void (const juce::String&)> openUrl;

            std::vector<EtColumn> columns;
            std::vector<EtRow> rows;
            lang::Runtime* runtime = nullptr;   PanelServices* services = nullptr;
            EtDatePopover datePopover;
            juce::String name, lastIncoming { "\x01" }, shownSignature, lastSignature;
            int selRow = -1, selColumn = -1, editRow = -1, editColumn = -1, shownRows = -1;
            bool editing = false, statementOpen = false, saveHeld = false, shownBar = false;
            EtOutsideClicks outsideClicks;   // stopped first in ~EtTable
        };
    }

    void registerEditableTable (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("EditableTable", {}, [] { return std::make_unique<EtTable>(); }));
    }
}
