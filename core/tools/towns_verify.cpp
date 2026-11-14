// wb_towns_verify <map.wbmap> <content dir>: runs a county's towns forward with the core built
// with WB_TOWNS_VERIFY, which checks every kept picture of a town's land against a fresh one and
// stops the program when they differ (docs/core/api.md 17.5). Then a year with every town served
// as well as it can be, at the Saga pace.
#include <cstdio>
#include <string>

#include "wb/command.h"
#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/world.h"

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: wb_towns_verify <map.wbmap> <content dir>\n");
        return 2;
    }
    std::string err;
    const wb::ContentPtr content = wb::load_content_dir(argv[2], &err);
    std::string text;
    if (content == nullptr || !wb::read_file(argv[1], text)) {
        std::fprintf(stderr, "cannot load: %s\n", err.c_str());
        return 1;
    }
    wb::World w;
    if (!wb::map_load_text(w, content, text, &err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    wb::advance_towns(w, w.cal.year + 60);
    w.execute(wb::cmd::set_calendar_pace(5400));
    for (int i = 0; i < 5400; ++i) {
        for (wb::u32 s = 0; s < w.towns.slot_count(); ++s)
            if (w.towns.alive_at(s)) w.towns.at(s).service = 1100;
        w.step();
        w.events.clear();
    }
    std::printf("towns: every kept picture agreed with a fresh one; %s has %u people in %d\n", w.towns.at(0).name.c_str(), w.towns.at(0).population, w.cal.year);
    return 0;
}
