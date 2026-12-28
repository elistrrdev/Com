#include "launcher/painter.h"
#include "shared/version.h"

void Painter::draw_about() {
    const SysInfo& sys = state_.sysinfo;
    float left_w = w_ - 320.0f;
    put_text("About", fmt_.title, rect(20.0f, 82.0f, 200.0f, 38.0f), colors::TEXT_PRIMARY);
    put_text(
        "Com is a clean native Windows launcher for Minecraft Java Edition 1.7.10 and 1.8.9. All game files stay isolated in %APPDATA%\\Com-Client, and updates arrive automatically from GitHub Releases tags.",
        fmt_.body,
        rect(20.0f, 124.0f, left_w, 52.0f),
        colors::TEXT_MUTED);

    put_text("Launcher", fmt_.section, rect(20.0f, 186.0f, 200.0f, 22.0f), colors::TEXT_PRIMARY);
    fill_rr(rrect(20.0f, 214.0f, left_w, 66.0f, 10.0f), colors::BG_SURFACE);
    stroke_rr(rrect(20.0f, 214.0f, left_w, 66.0f, 10.0f), colors::BORDER);
    float col_w = left_w / 4.0f;
    const std::pair<const char*, std::string> facts[] = {
        {"Version", version::APP_VERSION},
        {"Branch", "main"},
        {"Locale", sys.locale},
        {"Java", sys.java_label},
    };
    for (size_t i = 0; i < std::size(facts); ++i) {
        float kx = 36.0f + static_cast<float>(i) * col_w;
        put_text(facts[i].first, fmt_.small_left, rect(kx, 226.0f, col_w - 16.0f, 18.0f), colors::TEXT_MUTED);
        put_text(facts[i].second, fmt_.body_bold, rect(kx, 246.0f, col_w - 16.0f, 22.0f), colors::TEXT_PRIMARY);
    }

    put_text("System", fmt_.section, rect(20.0f, 296.0f, 200.0f, 22.0f), colors::TEXT_PRIMARY);
    fill_rr(rrect(20.0f, 324.0f, left_w, 178.0f, 10.0f), colors::BG_SURFACE);
    stroke_rr(rrect(20.0f, 324.0f, left_w, 178.0f, 10.0f), colors::BORDER);
    const std::array<std::string, 3> hardware[] = {
        {"CPU", sys.cpu, sys.cpu_sub},
        {"Memory", sys.ram_label, "Physical RAM"},
        {"GPU", sys.gpu, sys.gpu_sub},
    };
    for (size_t i = 0; i < std::size(hardware); ++i) {
        float ry = 338.0f + static_cast<float>(i) * 54.0f;
        put_text(hardware[i][0], fmt_.small_left, rect(36.0f, ry, left_w - 48.0f, 16.0f), colors::TEXT_MUTED);
        put_text(hardware[i][1], fmt_.body_bold, rect(36.0f, ry + 15.0f, left_w - 48.0f, 20.0f), colors::TEXT_PRIMARY);
        put_text(hardware[i][2], fmt_.small_left, rect(36.0f, ry + 34.0f, left_w - 48.0f, 16.0f), colors::TEXT_DIM);
    }

    float rx = w_ - 280.0f;
    put_text("Resources", fmt_.section, rect(rx, 86.0f, 200.0f, 22.0f), colors::TEXT_PRIMARY);
    button(rx, 114.0f, 260.0f, 34.0f, "Support", false, hovered(Hit::AboutSupport));
    button(rx, 156.0f, 126.0f, 34.0f, "Documentation", false, hovered(Hit::AboutDocs));
    button(rx + 134.0f, 156.0f, 126.0f, 34.0f, "FAQ", false, hovered(Hit::AboutFaq));

    put_text("Logs", fmt_.section, rect(rx, 204.0f, 200.0f, 22.0f), colors::TEXT_PRIMARY);
    button(rx, 232.0f, 126.0f, 34.0f, "Logs (Folder)", false, hovered(Hit::AboutLogsDir));
    button(rx + 134.0f, 232.0f, 126.0f, 34.0f, "Logs (Latest)", false, hovered(Hit::AboutLogsLatest));

    put_text("Socials", fmt_.section, rect(rx, 280.0f, 200.0f, 22.0f), colors::TEXT_PRIMARY);
    button(rx, 308.0f, 126.0f, 34.0f, "Discord", false, hovered(Hit::AboutDiscord));
    button(rx + 134.0f, 308.0f, 126.0f, 34.0f, "GitHub", false, hovered(Hit::AboutGithub));
}