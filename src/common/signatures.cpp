#include "signatures.h"

#include <cstring>

#include "pattern.h"

namespace rlr {

namespace {
// How each location is used: docs/TECHNICAL.md. tests/tests.cpp checks that every pattern is unique in the
// game's code section (and sits at its known RVA for the supported build).
const std::vector<SigDef> kSigs = {
    // ---------------- frame pacing (Snowdrop) ----------------
    {"fps.prio1_max", "C5 FA 10 15 ?? ?? ?? ?? C5 FA 10 0D ?? ?? ?? ?? 48 8B 06 C6 44 24 20 00 48 89 F1 41 B1 01 FF 50 48",
     SigKind::Rip, 0, 4, 8, 0x83967B4, "float: priority-1 max FPS request (game init sets 60.0)"},
    {"fps.prio1_min", "C5 FA 10 15 ?? ?? ?? ?? C5 FA 10 0D ?? ?? ?? ?? 48 8B 06 C6 44 24 20 00 48 89 F1 41 B1 01 FF 50 48",
     SigKind::Rip, 0, 12, 16, 0x83967B0, "float: priority-1 min FPS request (never write <= 0)"},
    {"fps.prio0_user", "C5 FA 10 15 ?? ?? ?? ?? 48 8B 06 C6 44 24 20 00",
     SigKind::Rip, 0, 4, 8, 0x83967B8, "float: priority-0 request = user customFPSLimit or -1"},
    {"fps.pacer_ptr", "E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8B 01 C6 44 24 20 00",
     SigKind::Rip, 0, 8, 12, 0x89E7EE8, "ptr: frame pacer object (+0x4B0 effective max FPS)"},
    {"fps.request_framerate", "C5 F8 57 C0 C5 F8 2E C8 41 0F B6 C1 72 24 0F B6 91 A5 04 00 00",
     SigKind::Code, 0, 0, 0, 0x2CB5910, "code: RequestFrameRate(min,max,prio,flag) vfunc+0x48"},
    {"fps.limiter_read", "C5 FA 10 86 B0 04 00 00 C5 F0 57 C9 C5 F8 2E C1 76 44",
     SigKind::Code, 0, 0, 0, 0x2CB4E07, "code: limiter reads effective max FPS"},

    // ---------------- timing (Snowdrop clock / UbiArt ITF) ----------------
    {"time.itf_timestep", "56 57 53 48 83 EC 40 C5 F8 29 7C 24 30 C5 F8 29 74 24 20 C5 FA 10 05 ?? ?? ?? ?? C5 FA 11 81 C4 00 00 00",
     SigKind::Code, 0, 0, 0, 0x24E7610, "code: ITF timestep(fw) - modes at fw+0xA8"},
    {"time.frame_dt", "56 57 53 48 83 EC 40 C5 F8 29 7C 24 30 C5 F8 29 74 24 20 C5 FA 10 05 ?? ?? ?? ?? C5 FA 11 81 C4 00 00 00",
     SigKind::Rip, 0, 23, 27, 0x8715030, "float: scaled frame dt (Snowdrop clock)"},
    {"time.raw_dt", "C5 FB 11 0D ?? ?? ?? ?? 8D 51 01 4C",
     SigKind::Rip, 0, 4, 8, 0x8715050, "double: raw (unsmoothed) frame dt"},
    {"time.logic_dt", "C5 FA 10 B6 CC 00 00 00 C5 FA 11 35 ?? ?? ?? ?? 48 8B 01 FF 50 20",
     SigKind::Rip, 0, 12, 16, 0x87FA5C0, "float: ITF LOGICDT (dt of current logic tick)"},
    {"time.current_frame", "E8 ?? ?? ?? ?? FF 05 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D",
     SigKind::Rip, 0, 7, 11, 0x87FA5CC, "u32: ITF CURRENTFRAME (logic tick counter)"},

    // ---------------- resolution / aspect ----------------
    {"view.gfx_adapter_ptr", "48 8B 05 ?? ?? ?? ?? 8B 90 A4 0D 00 00",
     SigKind::Rip, 0, 3, 7, 0x87383B0, "ptr: UbiArt GFX adapter (+0xDA0/+0xDA4 screen W/H)"},
    {"view.system_adapter_ptr", "48 8B 0D ?? ?? ?? ?? 48 8B 01 FF 90 90 00 00 00 C5 FB 11 86 98",
     SigKind::Rip, 0, 3, 7, 0x8738540, "ptr: UbiArt SystemAdapter (+0xB4/+0xB8 res, +0xC8..+0xD4 rect)"},
    {"view.gfx_set_resolution", "56 48 83 EC 20 48 89 CE 8B 81 AC 0D 00 00 39 91 A8 0D 00 00",
     SigKind::Code, 0, 0, 0, 0x190ADE0, "code: GFX_Adapter::setResolution(w,h)"},
    {"view.aspect_gate", "83 79 0C 00 74 4B 48 83 C1 0C E8",
     SigKind::Code, 4, 0, 0, 0x457B92B, "code: je that applies the 16:9 viewport constraint"},
    {"view.cam_projection", "C5 FA 10 0D ?? ?? ?? ?? C5 F2 5E D0 C5 EA 59 9E 04 01 00 00",
     SigKind::Code, 0, 0, 0, 0x1BDCE53, "code: Snowdrop camera projection tan(fov/2) (horizontal FOV)"},
    {"view.cam_frustum_scale", "C5 FA 59 EE C5 52 5E 8E 04 01 00 00 C5 FA 10 8E 0C 01 00 00",
     SigKind::Code, 0, 0, 0, 0x1BDD4D0, "code: Snowdrop camera frustum scale"},
    // ---------------- render interpolation ----------------
    {"interp.mgr_ptr", "41 56 56 57 53 48 83 EC 38 C5 F8 29 74 24 20 48 8B 05 ?? ?? ?? ?? 8B B8 ?? ?? 00 00 48 85 FF 0F 84 ?? ?? ?? ?? C5 F8 28 F1 48 8B 98 ?? ?? 00 00 48 C1 E7 02 45 31 F6 EB 10 0F 1F 80 00 00 00 00 49 83 C6 04 4C 39 F7 74 62 42 8B 04 33 48 85 C0 74 EE 48 8B 0D ?? ?? ?? ?? 89 C2 83 E2",
     SigKind::Rip, 0, 0x12, 0x16, 0x8736E28, "ptr: ITF world/update manager (world flag +0x210; ACTIVE list offsets read from interp.active_walker)"},
    {"interp.idserver_ptr", "41 56 56 57 53 48 83 EC 38 C5 F8 29 74 24 20 48 8B 05 ?? ?? ?? ?? 8B B8 ?? ?? 00 00 48 85 FF 0F 84 ?? ?? ?? ?? C5 F8 28 F1 48 8B 98 ?? ?? 00 00 48 C1 E7 02 45 31 F6 EB 10 0F 1F 80 00 00 00 00 49 83 C6 04 4C 39 F7 74 62 42 8B 04 33 48 85 C0 74 EE 48 8B 0D ?? ?? ?? ?? 89 C2 83 E2",
     SigKind::Rip, 0, 0x55, 0x59, 0x87367F0, "ptr: ITF IdServer (ObjectRef -> object)"},
    {"interp.active_walker", "41 56 56 57 53 48 83 EC 28 8B B9 ?? ?? 00 00 48 85 FF 0F 84 ?? ?? ?? ?? 48 8B 99 ?? ?? 00 00 48 C1 E7 02 45 31 F6 EB ?? 0F 1F 84 00 00 00 00 00 49 83 C6 04 4C 39 F7 74 ?? 42 8B 04 33 48 85 C0 74 EE 48 8B 0D ?? ?? ?? ?? 89 C2 83 E2 0F",
     SigKind::Code, 0, 0, 0, 0x1A6B740, "code: manager ACTIVE-list walker (savePrevious pass); disp32 at +11/+27 = list count/data offsets"},
    {"interp.world_gate", "41 56 56 57 55 53 48 83 EC 30 C5 F8 29 74 24 20 41 83 78 14 00 0F 84 ?? ?? ?? ?? 4C 89 CB 4C 89 C6 48 89 CF 48 8B 05 ?? ?? ?? ?? 83 B8 ?? ?? 00 00 00 0F 84",
     SigKind::Code, 0, 0, 0, 0x1A73770, "code: activity push; loads the manager global (+39) and tests the world-active flag (disp32 at +45)"},
    {"interp.update_end", "48 83 EC 28 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 83 C4 28 E9 ?? ?? ?? ?? 56 48 83 EC 20 83 3D",
     SigKind::Code, 0, 0, 0, 0x24E7A00, "code: ITF job update-end (rcx = fw), after all engine transform writes"},
    {"interp.actor_interp", "56 57 48 83 EC 38 C5 F8 29 74 24 20 C5 F8 28 F1 48 89 CE E8 ?? ?? ?? ?? 83 BE 70",
     SigKind::Code, 0, 0, 0, 0x188D670, "code: Actor::interpolate (vtable slot 8)"},
    {"interp.comp_interp", "56 48 83 EC 40 C5 F8 29 74 24 30 48 89 CE 48 8B 49 20",
     SigKind::Code, 0, 0, 0, 0x1A105A0, "code: player visual component interpolate (component vtable slot 7)"},
    {"interp.node_flush", "56 57 53 48 83 EC 20 48 89 CF 48 8D B1 40 03 00 00 48 89 F1 E8 ?? ?? ?? ?? 80 BF 98 03 00 00 01",
     SigKind::Code, 0, 0, 0, 0xC88750, "code: render-node flush (pushes a deferred node's out + anim params)"},
    {"interp.camera_lerp", "41 56 56 57 53 48 81 EC C8 00 00 00 C5 78 29 8C 24 B0 00 00 00 C5 78 29 84 24 A0 00 00 00 C5 F8 29 BC 24 90 00 00 00 C5 F8 29 B4 24 80 00 00 00 48 8B",
     SigKind::Code, 0, 0, 0, 0x268F420, "code: per-frame camera lerp (diagnostics only)"},
    // ---------------- cutscene videos ----------------
    {"movie.hdr_rect", "C5 FB 10 18 C4 E2 79 18 25 ?? ?? ?? ?? C5 E0 57 DC C5 E0 16 D2 C4 E3 79 21 C1 10 C5 FB 12 C0 C5 E8 5E C0 C5 F8 29 84 24 80 03 00 00",
     SigKind::Code, 0x23, 0, 0, 0x3BE71F4, "code: HDR movie composite UV offset/scale store (rax = rect)"},
    {"movie.quad_atframe", "C4 C1 7A 10 47 10 C5 FA 11 44 24 7C 48 8B 0E E8 ?? ?? ?? ?? 48 8D 54 24 20 48 89 C1 E8 ?? ?? ?? ?? 48 89 D9",
     SigKind::Code, 0x14, 0, 0, 0x3FF8D0C, "code: Webm-at-frame node before AddImage (r15 = layout, desc = rsp+0x20)"},
    {"movie.quad", "89 94 24 88 00 00 00 48 8B 0F E8 ?? ?? ?? ?? 48 8D 54 24 20 48 89 C1 E8",
     SigKind::Code, 0xF, 0, 0, 0x3FF7C2C, "code: Webm node before AddImage (layout = [rdi], desc = rsp+0x20)"},
    {"movie.draw_walk", "4C 8D 83 18 01 00 00 48 89 74 24 20 4C 89 F1 48 89 DA 49 89 C1 E8",
     SigKind::Code, 7, 0, 0, 0x41575F4, "code: per-widget UI draw walk (rbx = layout, rax = &world, r8 = &primitive list)"},
    {"movie.info", "C4 C2 79 35 84 24 14 01 00 00 C4 E2 79 59 0D ?? ?? ?? ?? C5 F9 EB",
     SigKind::Code, 0, 0, 0, 0x3E36E26, "code: sequencer Movie block passes video W/H (r12+0x114) to the UI graph"},

    // ---------------- end-of-level results screen ----------------
    // Two sibling Snowdrop UI components that only update while the results screen is shown (found by sampling).
    {"results.widget_a", "41 56 56 57 55 53 48 83 EC 70 48 89 D7 48 89 CE 48 81 C1 F0 00 00 00",
     SigKind::Code, 0, 0, 0, 0x155A170, "code: results-screen UI component update (vtable slot 9)"},
    {"results.widget_b", "56 57 53 48 81 EC 90 00 00 00 48 89 D7 48 89 CE E8 ?? ?? ?? ??",
     SigKind::Code, 0, 0, 0, 0x4808990, "code: results-screen UI component update, sibling type (vtable slot 9)"},

    // ---------------- graphics settings (post-processing) ----------------
    {"settings.mgr", "41 56 56 57 53 48 81 EC 88 00 00 00 83 79 20 01 0F 84 ?? ?? ?? ?? 48 89 CE 48 8B 05 ?? ?? ?? ?? 80 B8 58 01 00 00 00",
     SigKind::Rip, 0, 28, 32, 0x8CE3E80, "data: graphics settings manager pointer (read in the enum setting's Apply)"},
    {"settings.bool_apply", "56 48 83 EC 30 83 79 20 01 0F 84 ?? ?? ?? ?? 48 89 CE 48 8B 05 ?? ?? ?? ?? 80 B8 58 01 00 00 00 75 ?? 48 8D 0D ?? ?? ?? ?? 31 D2 E8 ?? ?? ?? ?? C6 05 ?? ?? ?? ?? 01 48 8B 46 70 48 85 C0 74 ?? 48 8D 56 30 48 8B 4E 28 0F B6 89 A8 00 00 00",
     SigKind::Code, 0, 0, 0, 0x3E44C10, "code: bool graphics setting Apply() (setting vtable slot 7)"},
    {"app.frame", "C5 F8 29 BC 24 10 01 00 00 C5 F8 29 B4 24 00 01 00 00 48 89 CE 48 8B 81 B8 03 00 00",
     SigKind::Code, 0x12, 0, 0, 0x2CB3EF5, "code: application per-frame function, after its prologue (main thread, once per rendered frame; the prologue is left to other mods)"},

    // ---------------- startup screens ----------------
    // Registration of the engine's boolean switch "nointros" (0x12E is its source line number, which tells it
    // apart from the other switches registered by the same code shape). Both entries use the same match.
    {"intro.nointros", "56 48 83 EC 60 48 8D 05 ?? ?? ?? ?? 48 89 44 24 30 48 8D 05 ?? ?? ?? ?? 48 89 44 24 38 48 8D 05 ?? ?? ?? ?? 48 89 44 24 40 48 8D 05 ?? ?? ?? ?? 48 89 44 24 48 C7 44 24 50 2E 01 00 00 48 8D 4C 24 54 E8 ?? ?? ?? ?? C6 44 24 58 00 C6 44 24 2F 00 48 8D 35 ?? ?? ?? ??",
     SigKind::Rip, 0, 84, 88, 0x8D52BF8, "data: 'nointros' switch object (bool value at +0x10)"},
    {"intro.nointros_name", "56 48 83 EC 60 48 8D 05 ?? ?? ?? ?? 48 89 44 24 30 48 8D 05 ?? ?? ?? ?? 48 89 44 24 38 48 8D 05 ?? ?? ?? ?? 48 89 44 24 40 48 8D 05 ?? ?? ?? ?? 48 89 44 24 48 C7 44 24 50 2E 01 00 00 48 8D 4C 24 54 E8 ?? ?? ?? ?? C6 44 24 58 00 C6 44 24 2F 00 48 8D 35 ?? ?? ?? ??",
     SigKind::Rip, 0, 8, 12, 0x7C778DF, "data: name string of that switch (checked to read \"nointros\")"},
};
}  // namespace

const std::vector<SigDef>& AllSignatures() { return kSigs; }

const SigDef* FindSigDef(const std::string& name) {
    for (const auto& s : kSigs)
        if (name == s.name) return &s;
    return nullptr;
}

SigResult Resolve(const ImageInfo& img, const SigDef& def) {
    SigResult r;
    r.def = &def;
    r.base = img.base;
    const auto pat = ParsePattern(def.aob);
    if (!pat) return r;
    const auto hits = Scan(img.code.begin, img.code.size, *pat, 2);
    r.matches = hits.size();
    if (hits.size() != 1) return r;
    auto* m = const_cast<uint8_t*>(hits[0]);
    if (def.kind == SigKind::Code) {
        r.address = m + def.offset;
    } else {
        int32_t disp;
        std::memcpy(&disp, m + def.dispOffset, sizeof(disp));
        r.address = m + def.insnEnd + disp;
    }
    return r;
}

}  // namespace rlr
