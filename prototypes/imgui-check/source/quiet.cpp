#include "quiet.h"
#include "controls.h"
#include "inspector.h"
#include "look.h"
#include "motion.h"
#include <windows.h>

bool quiet::asked() {
    BOOL moves = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);
    return !moves;
}

void quiet::draw(const Pen& pen, float wide, float tall, Movement& movement) {
    if (movement != Movement::system || !asked()) return;
    static constexpr const char *words = "Windows has animations turned off.", *show = "Show movement", *keep = "Keep still";
    float said = text::width(fine, words), first = text::width(fineStrong, show) + 20, second = text::width(fine, keep) + 20;
    float across = 14 + said + 12 + first + 4 + second + 4;
    Box bar{(wide - look::gap - inspector::width - across) / 2, tall - 108, across, 32};
    shadow::draw(pen, bar, 16, pen.look.floating);
    pen.fill(bar, 16, pen.look.pane.solid);
    const Shadow rim[] = {pen.look.floating[0]};
    shadow::draw(pen, bar, 16, rim);
    text::draw(pen, fine, bar.x + 14, bar.y + 7, 18, pen.look.dim, words);

    Box yes{bar.x + 14 + said + 12, bar.y + 4, first, 24}, no{yes.right() + 4, yes.y, second, 24};
    if (controls::press(pen, show, yes)) movement = Movement::on;
    pen.fill(yes, 12, ImGui::IsItemHovered() ? pen.look.thumb : pen.look.lit);
    text::draw(pen, fineStrong, yes.x + 10, yes.y + 3, 18, pen.look.ink, show);
    if (controls::press(pen, keep, no)) movement = Movement::off;
    bool lit = ImGui::IsItemHovered();
    if (lit) pen.fill(no, 12, pen.look.lit);
    text::draw(pen, fine, no.x + 10, no.y + 3, 18, lit ? pen.look.ink : pen.look.dim, keep);
}
