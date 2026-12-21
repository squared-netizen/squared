// kit.termux's test: not shipped. tools/test_templates.lua
// runs it in a template.terminal.cpp workspace with
// kit.termux added. The JSON shapes are real termux-api
// output; off a phone, the commands are absent, and that
// must be reported, not crash.

import termux;
import std;

namespace
{

int failed = 0;

void
check(
    bool ok,
    std::string_view what,
    std::source_location where
    = std::source_location::current())
{
    if (!ok)
    {
        std::println(
            std::cerr,
            "termux_test.cpp:{}: {}",
            where.line(),
            what);
        ++failed;
    }
}

} // namespace

int
main()
{
    using sq::termux::Json;

    auto battery = Json::parse(
        R"({"health":"GOOD","percentage":78,)"
        R"("status":"DISCHARGING",)"
        R"("temperature":29.9,"current":-451000})");
    check(battery.has_value(), "battery parses");
    check(
        battery->int_or("percentage") == 78,
        "percentage");
    check(
        battery->int_or("current") == -451000,
        "a negative number");
    check(
        battery->string_or("absent", "dflt") == "dflt",
        "an absent key's fallback");

    auto wifi = Json::parse(
        R"({"mac_address":null,"ssid_hidden":false,)"
        R"("rssi":-52})");
    check(wifi.has_value(), "wifi parses");
    check((*wifi)["mac_address"].is_null(), "null");
    check(
        (*wifi)["ssid_hidden"].as_bool() == false,
        "false");

    auto sensor = Json::parse(
        R"({"Accel":{"values":[0.31,-0.07,9.79]}})");
    check(sensor.has_value(), "sensor parses");
    check(
        (*sensor)["Accel"]["values"].size() == 3,
        "an array in an object");
    check(
        (*sensor)["nope"]["also"][7].is_null(),
        "absent keys chain to null");

    auto dialog = Json::parse(
        R"({"code":-1,"text":"a\nb \"q\" \u00e9\u4e2d"})");
    check(dialog.has_value(), "dialog parses");
    const std::string text = dialog->string_or("text");
    check(
        text.find("\xc3\xa9") != std::string::npos,
        "a two-byte escape");
    check(
        text.find("\xe4\xb8\xad") != std::string::npos,
        "a three-byte escape");
    check(
        text.find('\n') != std::string::npos,
        "a newline escape");

    for (const char *bad :
         {"",
          "{",
          "{\"a\":}",
          "[1,]",
          "tru",
          "{\"a\":1}junk"})
    {
        check(
            !Json::parse(bad).has_value(),
            std::format("refuses {}", bad));
    }

    auto types = Json::parse(R"({"n":5,"s":"5"})");
    check(
        !(*types)["n"].as_string().has_value(),
        "a number is no string");
    check(
        !(*types)["s"].as_number().has_value(),
        "a string is no number");

    using sq::termux::detail::shell_quote;
    check(
        shell_quote("it's") == R"('it'\''s')",
        "a quote is closed and reopened");
    check(
        shell_quote("; rm -rf /") == "'; rm -rf /'",
        "a command stays one word");
    check(
        shell_quote("$(whoami)") == "'$(whoami)'",
        "no substitution");

    if (!sq::termux::available())
    {
        const auto probe = sq::termux::probe();
        check(!probe.ok, "probe fails off a phone");
        check(!probe.error.empty(), "and says why");
    }

    return failed == 0 ? 0 : 1;
}
