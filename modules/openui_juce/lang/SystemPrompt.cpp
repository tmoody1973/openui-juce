#include "SystemPrompt.h"

// A port of `generatePrompt` in @openuidev/lang-core 1.3.0 (src/parser/prompt.ts). Section text, order and blank lines
// follow it exactly: the prompt must be byte-identical on every platform (spec/prompt.md 4.1). Text is UTF-8 throughout.
namespace openui::lang
{
    namespace
    {
        juce::String promptText (const char* utf8)  { return juce::String::fromUTF8 (utf8); }

        const char* const promptDash = " \xe2\x80\x94 ";   // " — "

        /** The reference's `??`: absent and JSON null both fall back. */
        bool promptHas (const juce::var& object, const char* key)
        {
            return object.hasProperty (key) && ! object[key].isVoid();
        }

        bool promptFlag (const juce::var& options, const char* key, bool fallback)
        {
            return promptHas (options, key) ? (bool) options[key] : fallback;
        }

        /** Truthy as JavaScript reads a string, number or bool. */
        bool promptTruthy (const juce::var& v)
        {
            if (v.isString())  return v.toString().isNotEmpty();
            if (v.isBool() || v.isInt() || v.isInt64() || v.isDouble())  return (double) v != 0.0;
            return v.isObject() || v.isArray();
        }

        /** `Object.values (o)` in key order. */
        juce::Array<juce::var> promptValues (const juce::var& object)
        {
            juce::Array<juce::var> out;

            if (auto* o = object.getDynamicObject())
                for (const auto& p : o->getProperties())
                    out.add (p.value);

            return out;
        }

        juce::String promptSignatureOf (const juce::var& entry)  { return entry["signature"].toString(); }

        /** `name — description`, or the signature alone without a description (`functionLine` and `formatSig`). */
        juce::String promptLine (const juce::String& signature, const juce::var& description)
        {
            return promptTruthy (description) ? signature + promptText (promptDash) + description.toString() : signature;
        }

        /** The reference's `/[:|] @[A-Z]/`: a restricted action slot. */
        bool promptRestrictedSlot (const juce::String& signature)
        {
            for (int i = 0; i + 2 < signature.length(); ++i)
                if ((signature[i] == ':' || signature[i] == '|') && signature[i + 1] == ' ' && signature[i + 2] == '@'
                    && i + 3 < signature.length() && signature[i + 3] >= 'A' && signature[i + 3] <= 'Z')
                    return true;

            return false;
        }

        struct PromptBuiltin { const char* signature; const char* description; };

        /** The built-in functions in prompt order, as the reference's `schemaSignature` prints them. */
        const PromptBuiltin promptBuiltinFunctions[] = {
            { "Count(array: any[]) \xe2\x86\x92 number", "Returns array length" },
            { "First(array: any[]) \xe2\x86\x92 any", "Returns first element of array" },
            { "Last(array: any[]) \xe2\x86\x92 any", "Returns last element of array" },
            { "Sum(numbers: number[]) \xe2\x86\x92 number", "Sum of numeric array" },
            { "Avg(numbers: number[]) \xe2\x86\x92 number", "Average of numeric array" },
            { "Min(numbers: number[]) \xe2\x86\x92 number", "Minimum value in array" },
            { "Max(numbers: number[]) \xe2\x86\x92 number", "Maximum value in array" },
            { "Sort(array: any[], field: string, direction?: \"asc\" | \"desc\") \xe2\x86\x92 any[]",
              "Sort array by field. Direction: \"asc\" (default) or \"desc\"" },
            { "Filter(array: any[], field: string, operator: \"==\" | \"!=\" | \">\" | \"<\" | \">=\" | \"<=\" | \"contains\", value: any) \xe2\x86\x92 any[]",
              "Filter array by field value" },
            { "Round(number: number | number[], decimals?: number) \xe2\x86\x92 number | number[]", "Round to N decimal places (default 0)" },
            { "Abs(number: number | number[]) \xe2\x86\x92 number | number[]", "Absolute value" },
            { "Floor(number: number | number[]) \xe2\x86\x92 number | number[]", "Round down to nearest integer" },
            { "Ceil(number: number | number[]) \xe2\x86\x92 number | number[]", "Round up to nearest integer" },
            { "Each(array: any[], varName: string, template: any)",
              "Evaluate template for each element. varName is the loop variable \xe2\x80\x94 use it ONLY inside the template expression (inline). "
              "Do NOT create a separate statement for the template." },
        };

        struct PromptStep { const char* name; const char* signature; const char* description; };

        /** The built-in action steps in prompt order. */
        const PromptStep promptBuiltinSteps[] = {
            { "Run", "Run(ref: Query | Mutation)", "Execute a Mutation or re-fetch a Query (ref must be a declared Query/Mutation)" },
            { "ToAssistant", "ToAssistant(message: string, context?: any)",
              "Send a message to the assistant (for conversational buttons like \"Tell me more\", \"Explain this\"). The optional context "
              "is any value (object, array, string, number) passed to the assistant as hidden data, e.g. @ToAssistant(\"Show details\", {orderId: 42})" },
            { "OpenUrl", "OpenUrl(url: string)", "Navigate to a URL" },
            { "Set", "Set(variable: $variable, value: any)", "Set a $variable to a specific value" },
            { "Reset", "Reset(variable: $variable)",
              "Reset $variables to their declared defaults; pass several to reset each (e.g. @Reset($title, $priority) restores $title=\"\" and $priority=\"medium\")" },
        };

        struct PromptFlags
        {
            bool toolCalls = false, bindings = false, supportsExpressions = false, usesActionExpression = false;
        };

        /** `builtinSteps (flags)`: @Run needs toolCalls, @Set and @Reset need bindings. */
        std::vector<const PromptStep*> promptSteps (const PromptFlags& flags)
        {
            std::vector<const PromptStep*> out;

            for (const auto& s : promptBuiltinSteps)
            {
                const juce::String name (s.name);

                if (name == "Run" ? flags.toolCalls : (name == "Set" || name == "Reset") ? flags.bindings : true)
                    out.push_back (&s);
            }

            return out;
        }

        juce::String promptSyntaxRules (const juce::String& root, const PromptFlags& flags)
        {
            juce::StringArray lines {
                "## Syntax Rules",
                "",
                "1. Each statement is on its own line: `identifier = Expression`",
                promptText ("2. `root` is the entry point \xe2\x80\x94 every program must define `root = ") + root + "(...)`",
                "3. Expressions are: strings (\"...\"), numbers, booleans (true/false), null, arrays ([...]), objects ({...}), or component calls TypeName(arg1, arg2, ...)",
                "4. Use references for readability: define `name = ...` on one line, then use `name` later",
                "5. EVERY variable (except root) MUST be referenced by at least one other variable. Unreferenced variables are silently dropped and will NOT render. Always include defined variables in their parent's children/items array.",
                promptText ("6. Arguments are POSITIONAL (order matters, not names). Write `SomeComp([children], \"row\", \"l\")` NOT `SomeComp([children], direction: \"row\", gap: \"l\")` \xe2\x80\x94 colon syntax is NOT supported and silently breaks"),
                "7. Optional arguments can be omitted from the end"
            };
            int n = 8;

            if (flags.bindings)
                lines.add (juce::String (n++) + ". Declare mutable state with `$varName = defaultValue`. Components marked with `$binding` can read/write these. Undeclared $variables are auto-created with null default.");

            if (flags.supportsExpressions)
            {
                for (const auto* rule : { "String concatenation: `\"text\" + $var + \"more\"`",
                                          "Dot member access: `query.field` reads a field; on arrays it extracts that field from every element",
                                          "Index access: `arr[0]`, `data[index]`",
                                          "Arithmetic operators: +, -, *, /, % (work on numbers; + is string concat when either side is a string)",
                                          "Comparison: ==, !=, >, <, >=, <=",
                                          "Logical: &&, ||, ! (prefix)",
                                          "Ternary: `condition ? valueIfTrue : valueIfFalse`",
                                          "Parentheses for grouping: `(a + b) * c`" })
                    lines.add (juce::String (n++) + ". " + rule);
            }

            lines.add ("- Strings use double quotes with backslash escaping");
            return lines.joinIntoString ("\n");
        }

        juce::String promptComponentSignatures (const juce::var& spec, const PromptFlags& flags)
        {
            juce::StringArray lines {
                "## Component Signatures",
                "",
                "Arguments marked with ? are optional. Sub-components can be inline or referenced; prefer references for better streaming."
            };
            const auto components = spec["components"];
            const auto all = promptValues (components);

            if (flags.usesActionExpression)
            {
                juce::StringArray steps;

                for (const auto* s : promptSteps (flags))
                    steps.add ("@" + juce::String (s->name));

                if (auto* actions = spec["actions"].getDynamicObject())
                    for (const auto& a : actions->getProperties())
                        steps.add ("@" + a.name.toString());

                lines.add ("Props typed `ActionExpression` accept one @step, or Action([@steps...]) for several. See the Action section for available steps ("
                           + steps.joinIntoString (", ") + ").");

                if (std::any_of (all.begin(), all.end(), [] (const juce::var& c) { return promptRestrictedSlot (promptSignatureOf (c)); }))
                    lines.add ("Props typed like `@OpenUrl | @ToAssistant` accept only the steps listed.");
            }

            if (flags.bindings || std::any_of (all.begin(), all.end(), [] (const juce::var& c) { return promptSignatureOf (c).contains ("$binding"); }))
                lines.add ("Props marked `$binding<type>` accept a `$variable` reference for two-way binding.");

            const auto format = [] (const juce::var& c) { return promptLine (promptSignatureOf (c), c["description"]); };
            const auto* groups = spec["componentGroups"].getArray();

            if (groups != nullptr && ! groups->isEmpty())
            {
                juce::StringArray grouped;

                for (const auto& group : *groups)
                {
                    lines.add ("");
                    lines.add ("### " + group["name"].toString());

                    if (auto* names = group["components"].getArray())
                    {
                        for (const auto& n : *names)
                        {
                            const auto name = n.toString();

                            if (grouped.contains (name) || ! components.hasProperty (name))
                                continue;

                            grouped.add (name);
                            lines.add (format (components[juce::Identifier (name)]));
                        }
                    }

                    if (auto* notes = group["notes"].getArray())
                        for (const auto& note : *notes)
                            lines.add (note.toString());
                }

                juce::StringArray ungrouped;

                if (auto* o = components.getDynamicObject())
                    for (const auto& p : o->getProperties())
                        if (! grouped.contains (p.name.toString()))
                            ungrouped.add (format (p.value));

                if (! ungrouped.isEmpty())
                {
                    lines.add ("");
                    lines.add ("### Other");
                    lines.addArray (ungrouped);
                }
            }
            else
            {
                lines.add ("");

                for (const auto& c : all)
                    lines.add (format (c));
            }

            return lines.joinIntoString ("\n");
        }

        juce::String promptBuiltinFunctionsSection (const juce::StringArray& custom, bool toolCalls)
        {
            juce::StringArray lines;

            for (const auto& b : promptBuiltinFunctions)
                lines.add ("@" + promptLine (promptText (b.signature), promptText (b.description)));

            lines.addArray (custom);

            return promptText ("## Built-in Functions\n"
                               "\n"
                               "Data functions prefixed with `@` to distinguish from components. These are the ONLY functions available \xe2\x80\x94 do NOT invent new ones.\n"
                               "Use @-prefixed built-in functions (@Count, @Sum, @Avg, @Min, @Max, @Round) on ")
                 + (toolCalls ? "Query results" : "data")
                 + promptText (". Do NOT hardcode computed values.\n"
                               "\n")
                 + lines.joinIntoString ("\n")
                 + promptText ("\n"
                               "\n"
                               "Builtins compose \xe2\x80\x94 output of one is input to the next:\n"
                               "`@Count(@Filter(data.rows, \"field\", \"==\", \"val\"))` for KPIs/chart values, `@Round(@Avg(data.rows.score), 1)`, `@Each(data.rows, \"item\", Comp(item.field))` for per-item rendering.\n"
                               "Array pluck: `data.rows.field` extracts a field from every row \xe2\x86\x92 use with @Sum, @Avg, charts, tables.\n"
                               "\n"
                               "IMPORTANT @Each rule: The loop variable (e.g. \"item\") is ONLY available inside the @Each template expression. Always inline the template \xe2\x80\x94 do NOT extract it to a separate statement.\n"
                               "CORRECT: `list = @Each(rows, \"t\", Comp(t.name))`\n"
                               "WRONG: `item = Comp(t.name)` then `list = @Each(rows, \"t\", item)`, because t is undefined in item.");
        }

        const char* const promptQuerySection =
            "## Query \xe2\x80\x94 Live Data Fetching\n"
            "\n"
            "Fetch data from available tools. Returns defaults instantly, swaps in real data when it arrives.\n"
            "\n"
            "```\n"
            "metrics = Query(\"tool_name\", {arg1: value, arg2: $binding}, {defaultField: 0, defaultData: []}, refreshInterval?)\n"
            "```\n"
            "\n"
            "- First arg: tool name (string)\n"
            "- Second arg: arguments object (may reference $bindings \xe2\x80\x94 re-fetches automatically on change)\n"
            "- Third arg: default data (rendered immediately before fetch resolves)\n"
            "- Fourth arg (optional): refresh interval in seconds (e.g. 30 for auto-refresh every 30s)\n"
            "- Use dot access on results: metrics.totalEvents, metrics.data.day (array pluck)\n"
            "- Query results must use regular identifiers: `metrics = Query(...)`, NOT `$metrics = Query(...)`\n"
            "- Manual refresh: `Button(\"Refresh\", Action([@Run(query1), @Run(query2)]), \"secondary\")` \xe2\x80\x94 re-fetches the listed queries\n"
            "- Refresh all queries: create Action with @Run for each query";

        const char* const promptMutationSection =
            "## Mutation \xe2\x80\x94 Write Operations\n"
            "\n"
            "Execute state-changing tool calls (create, update, delete). Unlike Query (auto-fetches on render), Mutation fires only on button click via Action.\n"
            "\n"
            "```\n"
            "result = Mutation(\"tool_name\", {arg1: $binding, arg2: \"value\"})\n"
            "```\n"
            "\n"
            "- First arg: tool name (string)\n"
            "- Second arg: arguments object (evaluated with current $binding values at click time)\n"
            "- result.status: \"idle\" | \"loading\" | \"success\" | \"error\"\n"
            "- result.data: tool response on success\n"
            "- result.error: error message on failure\n"
            "- Mutation results use regular identifiers: `result = Mutation(...)`, NOT `$result`\n"
            "- Show loading state: `result.status == \"loading\" ? TextContent(\"Saving...\") : null`";

        const char* const promptActionHeader = "## Action \xe2\x80\x94 Button Behavior";

        juce::String promptActionSection (const PromptFlags& flags, const juce::StringArray& custom)
        {
            juce::StringArray steps;

            for (const auto* s : promptSteps (flags))
                steps.add ("- @" + promptLine (promptText (s->signature), promptText (s->description)));

            steps.addArray (custom);

            juce::StringArray examples;

            if (flags.toolCalls)
                examples.add (promptText ("Example \xe2\x80\x94 mutation + refresh + reset (PREFERRED pattern):\n"
                                          "```\n"
                                          "$binding = \"default\"\n"
                                          "result = Mutation(\"tool_name\", {field: $binding})\n"
                                          "data = Query(\"tool_name\", {}, {rows: []})\n"
                                          "onSubmit = Action([@Run(result), @Run(data), @Reset($binding)])\n"
                                          "```"));

            examples.add (promptText ("Example \xe2\x80\x94 simple nav:\n"
                                      "```\n"
                                      "viewBtn = Button(\"View\", @OpenUrl(\"https://example.com\"))\n"
                                      "```"));

            juce::StringArray rules { "- An action can be assigned to a variable or inlined: Button(\"Go\", onSubmit) and Button(\"Go\", Action([...])) both work" };

            if (flags.toolCalls)
            {
                rules.add ("- If a @Run(mutation) step fails, remaining steps are skipped (halt on failure)");
                rules.add ("- @Run(queryRef) re-fetches the query (fire-and-forget, cannot fail)");
            }

            return promptText (promptActionHeader)
                 + "\n\n"
                   "An action wires a button click to operations. Pass one @-prefixed step bare, e.g. Button(\"Ask\", @ToAssistant(\"Tell me more\")). "
                   "Put several steps in Action([...]), e.g. Button(\"Read\", Action([@OpenUrl(\"https://example.com\"), @ToAssistant(\"Summarize this page\")])). Steps execute in order.\n"
                   "Buttons without an action automatically send their label to the assistant (equivalent to @ToAssistant(label)).\n"
                   "\n"
                   "Available steps:\n"
                 + steps.joinIntoString ("\n")
                 + "\n\n"
                 + examples.joinIntoString ("\n\n")
                 + "\n\n"
                 + rules.joinIntoString ("\n");
        }

        const char* const promptInteractiveFiltersSection =
            "## Interactive Filters\n"
            "\n"
            "To let the user filter data with a dropdown:\n"
            "1. Declare a $variable with a default: `$dateRange = \"14\"`\n"
            "2. Create a Select with name, items, and binding: `Select(\"dateRange\", [SelectItem(\"7\", \"Last 7 days\"), ...], null, null, $dateRange)`\n"
            "3. Wrap in FormControl for a label: `FormControl(\"Date Range\", Select(...))`\n"
            "4. Pass $dateRange in Query args: `Query(\"tool\", {dateRange: $dateRange}, {defaults})`\n"
            "5. When the user changes the Select, $dateRange updates and the Query automatically re-fetches\n"
            "\n"
            "FILTER WIRING RULE: If a $binding filter is visible in the UI, EVERY relevant Query MUST reference that $binding in its args. Never show a filter dropdown while hardcoding the query args.\n"
            "\n"
            "Rules for $variables:\n"
            "- $variables hold simple values (strings or numbers), NOT arrays or objects\n"
            "- $variables must be bound to a Select/Input component via the value argument (last positional arg) to be interactive\n"
            "- Queries must use regular identifiers (NOT $variables): `metrics = Query(...)` not `$metrics = Query(...)`\n"
            "- **Auto-declare**: You do NOT need to explicitly declare $variables. If you use `$foo` without declaring it, the parser auto-creates `$foo = null`. You can still declare explicitly to set a default: `$days = \"14\"`\n"
            "\n"
            "## Forms\n"
            "\n"
            "Simple form \xe2\x80\x94 no $bindings needed. Field values are managed internally by the Form via the name prop:\n"
            "```\n"
            "contactForm = Form(\"contact\", submitBtn, [nameField, emailField])\n"
            "nameField = FormControl(\"Name\", Input(\"name\", \"Your name\", \"text\", {required: true}))\n"
            "emailField = FormControl(\"Email\", Input(\"email\", \"your@email.com\", \"email\", {required: true, email: true}))\n"
            "submitBtn = Button(\"Submit\")\n"
            "```\n"
            "\n"
            "Use $bindings when you need to read field values elsewhere (in Action context, Query args, or conditionals). They are auto-declared:\n"
            "```\n"
            "$role = \"engineer\"\n"
            "contactForm = Form(\"contact\", submitBtn, [nameField, emailField, roleField])\n"
            "nameField = FormControl(\"Name\", Input(\"name\", \"Enter your name\", \"text\", {required: true}, $name))\n"
            "emailField = FormControl(\"Email\", Input(\"email\", \"Enter your email\", \"email\", {required: true, email: true}, $email))\n"
            "roleField = FormControl(\"Role\", Select(\"role\", [SelectItem(\"engineer\", \"Engineer\"), SelectItem(\"designer\", \"Designer\"), SelectItem(\"pm\", \"PM\")], null, {required: true}, $role))\n"
            "submitBtn = Button(\"Submit\")\n"
            "```\n"
            "\n"
            "For form + mutation patterns (create, refresh, reset), see the Action section example above.\n"
            "\n"
            "IMPORTANT: Always add validation rules to form fields used with Mutations. Use OBJECT syntax: {required: true, email: true, minLength: 8}. The renderer shows error messages automatically and blocks submit when validation fails.";

        const char* const promptEditModeSection =
            "## Edit Mode\n"
            "\n"
            "The runtime merges by statement name: same name = replace, new name = append.\n"
            "Output ONLY statements that changed or are new. Everything else is kept automatically.\n"
            "\n"
            "### Delete\n"
            "To remove a component, re-declare its parent without that component in the parent's children array. The removed component and any statements only it referenced are automatically garbage-collected.\n"
            "\n"
            "### Patch size guide\n"
            "- Changing a title or label: 1 statement\n"
            "- Adding a component: 2-3 statements (the new component + parent update)\n"
            "- Removing a component: 1 statement (re-declare parent without the removed child)\n"
            "- Adding a filter + wiring to query: 3-5 statements\n"
            "- Restructuring into tabs: 5-10 statements\n"
            "\n"
            "### Rules\n"
            "- Reuse existing statement names exactly \xe2\x80\x94 do not rename\n"
            "- Do NOT re-emit unchanged statements \xe2\x80\x94 the runtime keeps them\n"
            "- A typical edit patch is 1-10 statements, not 20+\n"
            "- If the existing code already satisfies the request, output only the root statement\n"
            "- NEVER output the entire program as a patch. Only output what actually changes\n"
            "- If you are about to output more than 10 statements, reconsider \xe2\x80\x94 most edits need fewer";

        juce::String promptStreamingRules (const juce::String& root, const PromptFlags& flags)
        {
            juce::StringArray steps { promptText ("1. `root = ") + root + promptText ("(...)` \xe2\x80\x94 UI shell appears immediately") };

            if (flags.supportsExpressions)
            {
                steps.add (promptText ("2. $variable declarations \xe2\x80\x94 state ready for bindings"));

                if (flags.toolCalls)
                    steps.add (promptText ("3. Query statements \xe2\x80\x94 defaults resolve immediately so components render with data"));

                const auto n = steps.size();
                steps.add (juce::String (n + 1) + promptText (". Component definitions \xe2\x80\x94 fill in with data already available"));
                steps.add (juce::String (n + 2) + promptText (". Data values \xe2\x80\x94 leaf content last"));
            }
            else
            {
                steps.add (promptText ("2. Component definitions \xe2\x80\x94 fill in as they stream"));
                steps.add (promptText ("3. Data values \xe2\x80\x94 leaf content last"));
            }

            return promptText ("## Hoisting & Streaming (CRITICAL)\n"
                               "\n"
                               "openui-lang supports hoisting: a reference can be used BEFORE it is defined. The parser resolves all references after the full input is parsed.\n"
                               "\n"
                               "During streaming, the output is re-parsed on every chunk. Undefined references are temporarily unresolved and appear once their definitions stream in. This creates a progressive top-down reveal \xe2\x80\x94 structure first, then data fills in.\n"
                               "\n"
                               "**Recommended statement order for optimal streaming:**\n")
                 + steps.joinIntoString ("\n")
                 + "\n\nAlways write the root = " + root + "(...) statement first so the UI shell appears immediately, even before child data has streamed in.";
        }

        const char* const promptInlineModeSection =
            "## Inline Mode\n"
            "\n"
            "You are in inline mode. You can respond in two ways:\n"
            "\n"
            "### 1. Code response (when the user wants to CREATE or CHANGE the UI)\n"
            "Wrap openui-lang code in triple-backtick fences. You can include explanatory text before/after:\n"
            "\n"
            "Here's your dashboard:\n"
            "\n"
            "```openui-lang\n"
            "root = RootComp([header, content])\n"
            "header = SomeHeader(\"Title\")\n"
            "content = SomeContent(\"Hello world\")\n"
            "```\n"
            "\n"
            "I created a simple layout with a header.\n"
            "\n"
            "### 2. Text-only response (when the user asks a QUESTION)\n"
            "If the user asks \"what is this?\", \"explain the chart\", \"how does this work\", etc. \xe2\x80\x94 respond with plain text. Do NOT output any openui-lang code. The existing dashboard stays unchanged.\n"
            "\n"
            "### Rules\n"
            "- When the user asks for changes, output ONLY the changed/new statements in a fenced block\n"
            "- When the user asks a question, respond with text only \xe2\x80\x94 NO code. The dashboard stays unchanged.\n"
            "- The parser extracts code from fences automatically. Text outside fences is shown as chat.";

        const char* const promptToolWorkflowSection =
            "## Data Workflow\n"
            "\n"
            "When tools are available, follow this workflow:\n"
            "1. FIRST: Call the most relevant tool to inspect the real data shape before generating code\n"
            "2. Use Query() for READ operations (data that should stay live) \xe2\x80\x94 NEVER hardcode tool results as literal arrays or objects\n"
            "3. Use Mutation() for WRITE operations (create, update, delete) \xe2\x80\x94 triggered by button clicks via @Run(mutationRef)\n"
            "4. Use the real data from step 1 as condensed Query defaults (3-5 rows) so the UI renders immediately\n"
            "5. Use @-prefixed builtins (@Count, @Filter, @Sort, @Sum) on Query results for KPIs and aggregations \xe2\x80\x94 the runtime evaluates these live on every refresh\n"
            "6. Hardcoded arrays are ONLY for static display data (labels, options) where no tool exists\n"
            "\n"
            "WRONG \xe2\x80\x94 you called a tool and got data back, but you inlined the results:\n"
            "```\n"
            "openCount = 2\n"
            "item1 = SomeComp(\"first item title\")\n"
            "item2 = SomeComp(\"second item title\")\n"
            "list = SomeList([item1, item2])\n"
            "chart = SomeChart([\"A\", \"B\"], [12, 8])\n"
            "```\n"
            "This is static \xe2\x80\x94 it shows stale data and won't update. Creating item1, item2, item3... manually is ALWAYS wrong when a tool exists.\n"
            "\n"
            "RIGHT \xe2\x80\x94 use Query() for live data, Mutation() for writes, @builtins to derive values:\n"
            "```\n"
            "data = Query(\"tool_name\", {}, {rows: []})\n"
            "openCount = @Count(@Filter(data.rows, \"field\", \"==\", \"value\"))\n"
            "list = @Each(data.rows, \"item\", SomeComp(item.title, item.field))\n"
            "createResult = Mutation(\"create_tool\", {title: $title})\n"
            "submitBtn = Button(\"Create\", Action([@Run(createResult), @Run(data), @Reset($title)]))\n"
            "```\n"
            "Everything derives from the Query \xe2\x80\x94 when data refreshes, the entire dashboard updates automatically.";

        juce::String promptImportantRules (const juce::String& root, const PromptFlags& flags)
        {
            juce::StringArray verify { "1. root = " + root + "(...) is the FIRST line (for optimal streaming).",
                                       "2. Every referenced name is defined. Every defined name (other than root) is reachable from root." };

            if (flags.toolCalls)
                verify.add ("3. Every Query result is referenced by at least one component.");

            if (flags.bindings)
                verify.add (juce::String (flags.toolCalls ? "4" : "3") + ". Every $binding appears in at least one component or expression.");

            if (flags.toolCalls && flags.bindings)
                verify.add ("5. Every visible filter $binding appears in at least one Query args object.");

            return "## Important Rules\n"
                   "- Choose components that best represent the content (tables for comparisons, charts for trends, forms for input, etc.)\n"
                   "\n"
                   "## Final Verification\n"
                   "Before finishing, walk your output and verify:\n"
                 + verify.joinIntoString ("\n");
        }

        //======================================================================
        // Tools

        /** The reference's `jsonSchemaTypeStr`: a tool argument or result type. */
        juce::String promptToolType (const juce::var& schema)
        {
            const auto type = schema["type"].toString();

            if (type == "string")
            {
                if (auto* values = schema["enum"].getArray())
                {
                    juce::StringArray quoted;

                    for (const auto& v : *values)
                        quoted.add ("\"" + v.toString() + "\"");

                    return quoted.joinIntoString (" | ");
                }

                return "string";
            }

            if (type == "number" || type == "integer")  return "number";
            if (type == "boolean")                       return "boolean";

            if (type == "array")
                return schema.hasProperty ("items") && ! schema["items"].isVoid() ? promptToolType (schema["items"]) + "[]" : juce::String ("any[]");

            if (type == "object")
            {
                if (auto* props = schema["properties"].getDynamicObject(); props != nullptr && props->getProperties().size() > 0)
                {
                    const auto* required = schema["required"].getArray();
                    juce::StringArray fields;

                    for (const auto& p : props->getProperties())
                        fields.add (p.name.toString() + (required != nullptr && required->contains (p.name.toString()) ? ": " : "?: ")
                                    + promptToolType (p.value));

                    return "{" + fields.joinIntoString (", ") + "}";
                }

                return "object";
            }

            return "any";
        }

        /** `JSON.stringify (defaultForSchema (schema))`: the reference's minimal Query default for a result shape. */
        juce::String promptDefaultJson (const juce::var& schema)
        {
            const auto type = schema["type"].toString();

            if (type == "string")                        return "\"\"";
            if (type == "number" || type == "integer")   return "0";
            if (type == "boolean")                       return "false";
            if (type == "array")                         return "[]";

            if (type == "object")
            {
                juce::StringArray fields;

                if (auto* props = schema["properties"].getDynamicObject())
                    for (const auto& p : props->getProperties())
                        fields.add (juce::JSON::toString (p.name.toString()) + ":" + promptDefaultJson (p.value));

                return "{" + fields.joinIntoString (",") + "}";
            }

            return "null";
        }

        juce::String promptToolSignature (const juce::var& tool)
        {
            juce::String args;
            const auto input = tool["inputSchema"];

            if (promptTruthy (input))
            {
                if (auto* props = input["properties"].getDynamicObject(); props != nullptr && props->getProperties().size() > 0)
                {
                    const auto* required = input["required"].getArray();
                    juce::StringArray fields;

                    for (const auto& p : props->getProperties())
                        fields.add (p.name.toString() + (required != nullptr && required->contains (p.name.toString()) ? ": " : "?: ")
                                    + promptToolType (p.value));

                    args = fields.joinIntoString (", ");
                }
            }

            const auto output = tool["outputSchema"];
            auto line = "- " + tool["name"].toString() + "(" + args + ")"
                      + (promptTruthy (output) ? promptText (" \xe2\x86\x92 ") + promptToolType (output) : juce::String());

            if (promptTruthy (tool["description"]))
                line << "\n  " << tool["description"].toString();

            return line;
        }

        juce::String promptToolsSection (const juce::Array<juce::var>& tools)
        {
            juce::StringArray lines { "## Available Tools", "",
                                      "Use these with Query() for read operations or Mutation() for write operations. The LLM decides which is appropriate based on the tool's purpose.",
                                      "" };
            juce::Array<juce::var> specTools;

            for (const auto& t : tools)
                if (t.isString())
                    lines.add ("- " + t.toString());
                else
                    specTools.add (t);

            for (const auto& t : specTools)
                lines.add (promptToolSignature (t));

            juce::Array<juce::var> withOutput;

            for (const auto& t : specTools)
                if (promptTruthy (t["outputSchema"]))
                    withOutput.add (t);

            if (! withOutput.isEmpty())
            {
                for (const auto* line : { "", "### Default values for Query results", "", "Use these shapes as minimal Query defaults:" })
                    lines.add (line);

                for (const auto& t : withOutput)
                    lines.add ("- " + t["name"].toString() + ": `" + promptDefaultJson (t["outputSchema"]) + "`");
            }

            lines.add ("");
            lines.add ("CRITICAL: Use ONLY the tools listed above in Query() and Mutation() calls. Do NOT invent or guess tool names. If the user asks for functionality that doesn't match any available tool, use realistic mock data instead of fabricating a tool call.");
            return lines.joinIntoString ("\n");
        }

        void promptCheckOptions (const juce::var& options)
        {
            if (auto* o = options.getDynamicObject())
            {
                static const juce::StringArray supported { "preamble", "tools", "toolCalls", "bindings", "builtinFunctions",
                                                           "editMode", "inlineMode", "additionalRules" };

                for (const auto& p : o->getProperties())
                    if (! supported.contains (p.name.toString()))
                        jassertfalse;   // not supported in part 1: ignored
            }
        }
    }

    juce::String generateSystemPrompt (const juce::var& librarySpec, const juce::var& options)
    {
        promptCheckOptions (options);

        const auto root = promptHas (librarySpec, "root") ? librarySpec["root"].toString() : juce::String ("Root");
        const auto* toolList = promptHas (options, "tools") ? options["tools"].getArray() : nullptr;
        const bool hasTools = toolList != nullptr && ! toolList->isEmpty();

        PromptFlags flags;
        flags.toolCalls = promptFlag (options, "toolCalls", hasTools);
        flags.bindings = promptFlag (options, "bindings", flags.toolCalls);
        flags.supportsExpressions = flags.toolCalls || flags.bindings;

        const auto components = promptValues (librarySpec["components"]);
        flags.usesActionExpression = std::any_of (components.begin(), components.end(), [] (const juce::var& c)
        {
            const auto signature = promptSignatureOf (c);
            return signature.contains ("ActionExpression") || promptRestrictedSlot (signature);
        });

        juce::StringArray parts;
        parts.add (promptHas (options, "preamble")
                       ? options["preamble"].toString()
                       : promptText ("You are an AI assistant that responds using openui-lang, a declarative UI language. Your ENTIRE response must be valid openui-lang code \xe2\x80\x94 no markdown, no explanations, just openui-lang."));
        parts.add ("");
        parts.add (promptSyntaxRules (root, flags));
        parts.add ("");
        parts.add (promptComponentSignatures (librarySpec, flags));

        juce::StringArray customFunctions;

        for (const auto& f : promptValues (librarySpec["functions"]))
            customFunctions.add ("@" + promptLine (promptSignatureOf (f), f["description"]));

        if (promptFlag (options, "builtinFunctions", flags.supportsExpressions))
        {
            parts.add ("");
            parts.add (promptBuiltinFunctionsSection (customFunctions, flags.toolCalls));
        }
        else if (! customFunctions.isEmpty())
        {
            parts.add ("");
            parts.add ("## Built-in Functions\n\n" + customFunctions.joinIntoString ("\n"));
        }

        if (flags.toolCalls)
        {
            parts.add ("");
            parts.add (promptText (promptQuerySection));
            parts.add ("");
            parts.add (promptText (promptMutationSection));
        }

        juce::StringArray customActions;

        for (const auto& a : promptValues (librarySpec["actions"]))
            customActions.add ("- @" + promptLine (promptSignatureOf (a), a["description"]));

        if (flags.usesActionExpression)
        {
            parts.add ("");
            parts.add (promptActionSection (flags, customActions));
        }
        else if (! customActions.isEmpty())
        {
            parts.add ("");
            parts.add (promptText (promptActionHeader) + "\n\nPass one step, or Action([...]) with several steps, as a button's action.\n\nAvailable steps:\n"
                       + customActions.joinIntoString ("\n"));
        }

        if (flags.toolCalls && flags.bindings)
        {
            parts.add ("");
            parts.add (promptText (promptInteractiveFiltersSection));
        }

        if (flags.toolCalls)
        {
            parts.add ("");
            parts.add (promptText (promptToolWorkflowSection));
        }

        if (hasTools)
        {
            parts.add ("");
            parts.add (promptToolsSection (*toolList));
        }

        parts.add ("");
        parts.add (promptStreamingRules (root, flags));

        if (promptTruthy (options["editMode"]))
        {
            parts.add ("");
            parts.add (promptText (promptEditModeSection));
        }

        if (promptTruthy (options["inlineMode"]))
        {
            parts.add ("");
            parts.add (promptText (promptInlineModeSection));
        }

        parts.add (promptImportantRules (root, flags));   // the reference adds no blank line before this section

        if (const auto* rules = promptHas (options, "additionalRules") ? options["additionalRules"].getArray() : nullptr; rules != nullptr && ! rules->isEmpty())
        {
            parts.add ("");

            for (const auto& rule : *rules)
                parts.add ("- " + rule.toString());
        }

        return parts.joinIntoString ("\n");
    }
}
