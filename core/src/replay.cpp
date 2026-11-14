#include "wb/replay.h"

#include "wb/mapfile.h"
#include "wb/text.h"

namespace wb {

bool replay_parse(std::string_view text, Replay& out, std::string* err) {
    out = Replay();
    TextScanner sc(text);
    TextLine ln;
    if (!sc.next(ln) || !ln.is("wbreplay") || ln[1] != "1") return text_error(err, 1, "not a wbreplay version 1 file");
    bool have_world = false;
    while (sc.next(ln)) {
        const std::string_view k = ln[0];
        if (k == "world") {
            if (ln[1] == "map") {
                out.map_file = std::string(ln[2]);
                if (out.map_file.empty()) return text_error(err, ln.line_no, "world map needs a file name");
            } else if (ln[1] == "new") {
                i64 seed = 0;
                if (!parse_i32(ln[2], out.width) || !parse_i32(ln[3], out.height) || !parse_i32(ln[4], out.base_level) || !parse_i64(ln[5], seed) ||
                    out.width < 1 || out.height < 1 || out.width > kMaxMapSize || out.height > kMaxMapSize || out.base_level < 0 ||
                    out.base_level > kMaxHeight || seed < 0)
                    return text_error(err, ln.line_no, "world new needs: width height base-level seed");
                out.seed = static_cast<u64>(seed);
            } else {
                return text_error(err, ln.line_no, "world must be 'new' or 'map'");
            }
            have_world = true;
        } else if (k == "cmd") {
            Command c;
            i32 company = 0;
            if (!parse_u32(ln[1], c.tick) || !parse_i32(ln[2], company) || company < 0 || company >= kMaxCompanies || !cmd_from_name(ln[3], c.type))
                return text_error(err, ln.line_no, "cmd needs: tick company name a0..a5 [\"text\"]");
            c.company = static_cast<u8>(company);
            for (std::size_t i = 0; i < 6; ++i)
                if (!parse_i32(ln[4 + i], c.a[i])) return text_error(err, ln.line_no, "cmd needs six integer arguments");
            // Then the text, when the command has one, "world <n>" when it is not the home world,
            // and "ext" with the numbers of its list.
            std::size_t at = 10;
            if (ln[at] == "world") {
                i32 wid = 0;
                if (!parse_i32(ln[at + 1], wid) || wid < 0 || wid > 255) return text_error(err, ln.line_no, "cmd: bad world");
                c.world = static_cast<WorldId>(wid);
                at += 2;
            }
            if (!(ln[at] == "ext" && ln.size() > at + 1) && at < ln.size()) {
                const std::string_view t = ln[at];
                for (std::size_t i = 0; i < t.size() && i + 1 < sizeof(c.text); ++i) c.text[i] = t[i];
                ++at;
                if (ln[at] == "world") {
                    i32 wid = 0;
                    if (!parse_i32(ln[at + 1], wid) || wid < 0 || wid > 255) return text_error(err, ln.line_no, "cmd: bad world");
                    c.world = static_cast<WorldId>(wid);
                    at += 2;
                }
            }
            if (at < ln.size()) {
                if (ln[at] != "ext") return text_error(err, ln.line_no, "cmd: expected 'ext' before the list");
                for (std::size_t i = at + 1; i < ln.size(); ++i) {
                    i32 v = 0;
                    if (!parse_i32(ln[i], v)) return text_error(err, ln.line_no, "cmd: bad number in the list");
                    c.ext.push_back(v);
                }
            }
            if (!out.commands.empty() && out.commands.back().tick > c.tick) return text_error(err, ln.line_no, "commands must be in tick order");
            out.commands.push_back(c);
        } else if (k == "check" || k == "end") {
            ReplayCheck ch;
            if (!parse_u32(ln[1], ch.tick) || !parse_hex_u64(ln[2], ch.hash)) return text_error(err, ln.line_no, "needs: tick hash");
            out.checks.push_back(ch);
            if (k == "end") {
                out.end_tick = ch.tick;
                break;
            }
        } else {
            return text_error(err, ln.line_no, "unknown keyword");
        }
    }
    if (!have_world) return text_error(err, 0, "replay has no 'world' line");
    return true;
}

void replay_write(const Replay& rp, std::string& out) {
    out.clear();
    out += "wbreplay 1\n";
    if (!rp.map_file.empty()) {
        out += "world map ";
        out += rp.map_file;
        out += "\n";
    } else {
        out += "world new ";
        append_int(out, rp.width);
        out += " ";
        append_int(out, rp.height);
        out += " ";
        append_int(out, rp.base_level);
        out += " ";
        append_int(out, static_cast<i64>(rp.seed));
        out += "\n";
    }
    for (const Command& c : rp.commands) {
        out += "cmd ";
        append_int(out, c.tick);
        out += " ";
        append_int(out, c.company);
        out += " ";
        out += cmd_name(c.type);
        for (const i32 v : c.a) {
            out += " ";
            append_int(out, v);
        }
        if (c.text[0] != 0) {
            out += " ";
            append_quoted(out, c.text);
        }
        if (c.world != kHomeWorld) {
            if (c.text[0] == 0) out += " \"\""; // (so that the text slot is not taken for the world)
            out += " world ";
            append_int(out, c.world);
        }
        if (!c.ext.empty()) {
            out += " ext";
            for (const i32 v : c.ext) {
                out += " ";
                append_int(out, v);
            }
        }
        out += "\n";
    }
    bool wrote_end = false;
    for (const ReplayCheck& ch : rp.checks) {
        const bool last = ch.tick == rp.end_tick && &ch == &rp.checks.back();
        out += last ? "end " : "check ";
        append_int(out, ch.tick);
        out += " ";
        append_hex_u64(out, ch.hash);
        out += "\n";
        wrote_end = wrote_end || last;
    }
    if (!wrote_end) {
        out += "end ";
        append_int(out, rp.end_tick);
        out += " ";
        append_hex_u64(out, 0);
        out += "\n";
    }
}

bool replay_run(const Replay& rp, ContentPtr content, std::string_view map_text, World& world, std::string* err,
                std::vector<ReplayCheck>* computed) {
    if (!rp.map_file.empty()) {
        if (!map_load_text(world, content, map_text, err)) return false;
    } else {
        world.init(content, rp.width, rp.height, rp.base_level, rp.seed);
    }
    if (computed != nullptr) computed->clear();
    std::size_t next_cmd = 0;
    std::size_t next_check = 0;
    for (;;) {
        while (next_check < rp.checks.size() && rp.checks[next_check].tick == world.tick) {
            const u64 h = world.hash();
            if (computed != nullptr) {
                ReplayCheck ch;
                ch.tick = world.tick;
                ch.hash = h;
                computed->push_back(ch);
            } else if (h != rp.checks[next_check].hash) {
                std::string msg = "state hash mismatch at tick ";
                append_int(msg, world.tick);
                msg += ": expected ";
                append_hex_u64(msg, rp.checks[next_check].hash);
                msg += ", got ";
                append_hex_u64(msg, h);
                return text_error(err, 0, msg);
            }
            ++next_check;
        }
        if (world.tick >= rp.end_tick) break;
        while (next_cmd < rp.commands.size() && rp.commands[next_cmd].tick <= world.tick) world.submit(rp.commands[next_cmd++]);
        world.step();
    }
    return true;
}

} // namespace wb
