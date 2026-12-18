Form.oui: written for openui-juce; the gallery and the form tests read it (gallery::sampleFormProgram)
Text.oui: written for openui-juce (the kpi lines follow genui-lib/prompt-options/index.ts openuiExamples Example 5; the Retro Electro-Disco line is openuiChatExamples Example 4)
BoldText.oui: written for openui-juce (kpi1 and kpi3 follow genui-lib/prompt-options/index.ts openuiExamples Example 5; p1footer's price follows the same example)
CodeBlock.oui: written for openui-juce (the reference has no CodeBlock example)
Card.oui: written for openui-juce (the total card follows docs/content/docs/openui-lang/patterns.mdx and evolution-guide.mdx L49: `kpi = Card([TextContent("Total", "small"), TextContent(..., "large-heavy")])`)
Callout.oui: written for openui-juce (the error and success lines follow docs/content/docs/openui-lang/queries-mutations.mdx L88-89; the bound `saved` line follows genui-lib/openuiLibrary.tsx `Callout("success", "Saved", "Done.", $showSuccess)`)
TextCallout.oui: written for openui-juce (the up and note lines are verbatim from benchmarks/samples/chart-with-data.oui L7 and pricing-page.oui L33)
Tag.oui: written for openui-juce (the icon line follows genui-lib/prompt-options/index.ts L165-166 `Tag("Must-See", lm1tagIcon, "sm", "info")`)
TagBlock.oui: written for openui-juce (the first line is verbatim from genui-lib/prompt-options/index.ts L353 chat Example 4)
IconText.oui: written for openui-juce (kpi1 and product follow genui-lib/prompt-options/index.ts Example 5 L54-55 and L68; visitors follows chat Example 1 L149)
ListBlock.oui: written for openui-juce (the first list is verbatim from genui-lib/prompt-options/index.ts chat Example 1 L187-190 `springList`/`sp1`, extended; ListItem appears inside it)
EntityList.oui: written for openui-juce (the `support` list is verbatim from genui-lib/prompt-options/index.ts chat Example 2 L261-264; the reference has no header/footer example; every row, header and footer object spells out `rightVariant` because the exported schema lists it as required, the reference's zod default fills it in)
Steps.oui: written for openui-juce (the reference has no Steps example; StepsItem appears inside it)
Table.oui: verbatim from genui-lib/prompt-options/index.ts Example 1 L8-15 (the reference report's section 10 example 1); Col appears inside it
TableActions.oui: written for openui-juce (the `tbl` statement is verbatim from docs/content/docs/openui-lang/patterns.mdx L51-55; the `tickets` data and the `$edit...` state are written here, in place of the Query that page reads them from)
EditableTable.oui: the `editTable`, `colName`, `colRole`, `roleEng`, `roleDesign`, `colStart`, `row1` and `row2` lines are verbatim from genui-lib/prompt-options/index.ts Example 6 L80-91 (the reference report section 11 example 6); the root and `tableHeader` lines are cut down to this component (the example's Form half is not part of Milestone 4)
Tabs.oui: verbatim from genui-lib/prompt-options/index.ts openuiExamples Example 4 L38-46 (the reference report's section 12 example 4); TabItem appears inside it
Accordion.oui: written for openui-juce (the reference standard library has no Accordion example; AccordionItem appears inside it)
Modal.oui: written for openui-juce around two verbatim lines of docs/content/docs/openui-lang/patterns.mdx (the reference report section 16 example: `editModal = Modal("Edit Ticket", $showEdit, [editForm])` at L62 and its `cancelBtn`); the root, opener, form and Save button are cut down here from that page's ticket example
Image.oui: written for openui-juce; its image URL is listed with its licence in IMAGES.md
ImageBlock.oui: written for openui-juce; its image URL is listed with its licence in IMAGES.md
ImageGallery.oui: written for openui-juce; its image URLs are listed with their licences in IMAGES.md
ImageText.oui: written for openui-juce; its image URLs are listed with their licences in IMAGES.md
ImageTextLarge.oui: written for openui-juce; its image URL is listed with its licence in IMAGES.md
Label.oui: written for openui-juce (signature from genui-lib/Label/index.tsx, `props: z.object({ text })`)
TextArea.oui: written for openui-juce (argument order from genui-lib/TextArea/index.tsx: name, placeholder, rows, rules, value)
Select.oui: written for openui-juce (argument order from genui-lib/Select/schema.ts: name, items, placeholder, rules, value, size; SelectItem is value, label)
SwitchGroup.oui: written for openui-juce (argument order from genui-lib/SwitchGroup/schema.ts: name, items, variant, value; SwitchItem is label, description, name, defaultChecked)
Chips.oui: written for openui-juce (argument order from genui-lib/Chips: name, type, items, rules, defaultValue; ChipItem is value, label, icon, disabled)
OptionCards.oui: written for openui-juce (argument order from genui-lib/OptionCards: name, type, items, rules, defaultValue; OptionCard is value, title, subtitle, topContent, disabled)
IconButton.oui: written for openui-juce (argument order from genui-lib/IconButton: name, icon, action, variant, size, shape)
Separator.oui: written for openui-juce (argument order from genui-lib/Separator/index.tsx: orientation, decorative)
BarChart.oui: written for openui-juce (argument order from genui-lib/BarChart: labels, series, variant, xLabel, yLabel, height; Series is category, values)
HorizontalBarChart.oui: written for openui-juce (argument order from genui-lib/HorizontalBarChart: labels, series, variant, xLabel, yLabel; Series is category, values)
