#pragma once

// The sample contact form (design 6.13) shared by the stillness test and, later, the preview app.
// Written as a model writes it: root and the Form first, their parts afterwards, so the controls
// arrive while the parent already exists. Argument order is the standard library's
// (vendor/openui-react-ui-0.20.3/library.json): Input(name, placeholder, type, rules, value),
// Slider(name, variant, min, max, step, defaultValue, label, rules, value), Button(label, action, variant).

namespace openui::sample
{
    inline constexpr const char* sampleFormProgram =
        "root = Stack([contact, status])\n"
        "contact = Form(\"contact\", Buttons([send, reset]), [nameField, emailField, volumeField, topicsField, planField])\n"
        "$name = \"\"\n"
        "$volume = [10]\n"
        "nameField = FormControl(\"Name\", nameInput)\n"
        "nameInput = Input(\"name\", \"Your name\", \"text\", {required: true}, $name)\n"
        "emailField = FormControl(\"Email\", emailInput)\n"
        "emailInput = Input(\"email\", \"you@example.com\", \"email\", {required: true, email: true})\n"
        "volumeField = FormControl(\"Volume\", volume)\n"
        "volume = Slider(\"volume\", \"continuous\", 0, 100, 1, [10], \"Volume\", {}, $volume)\n"
        "topicsField = FormControl(\"Topics\", topics)\n"
        "topics = CheckBoxGroup(\"topics\", [topicNews, topicTips])\n"
        "topicNews = CheckBoxItem(\"News\", \"Product news\", \"news\")\n"
        "topicTips = CheckBoxItem(\"Tips\", \"Usage tips\", \"tips\")\n"
        "planField = FormControl(\"Plan\", plan)\n"
        "plan = RadioGroup(\"plan\", [planFree, planPro, planTeam], \"free\")\n"
        "planFree = RadioItem(\"Free\", \"Just trying it\", \"free\")\n"
        "planPro = RadioItem(\"Pro\", \"For one person\", \"pro\")\n"
        "planTeam = RadioItem(\"Team\", \"For a group\", \"team\")\n"
        "status = TextContent(\"Fill in the form\")\n"
        "send = Button(\"Send\", @ToAssistant(\"Send\"), \"primary\")\n"
        "reset = Button(\"Reset\", @Reset($name), \"secondary\")\n";
}
