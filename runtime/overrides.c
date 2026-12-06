/*
 * Targeted native hooks for Asphalt 6 HD:
 *   - License bypass, WinMM waveOut audio pump, Mini Cooper paint overlay fix
 *   - CarControl auto-accelerate sync with PC Controls config
 *   - Native gameswf "PC CONTROLS" button & interactive key/controller rebinding
 *     submenu inside both main_menu_option.swf and igMenu.swf
 */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "mem.h"
#include "platform.h"
#include "controls.h"
#include "video.h"
#include "resolution.h"

void call_target(Cpu *c, uint8_t *mem, uint32_t target);
void call_original_target(Cpu *c, uint8_t *mem, uint32_t target);

/* Verified libasphalt6.so addresses:
 *   0x42cd90  ALicenseCheck::GetIMEI
 *   0x43d184  CustomizeControlsFlashEvent
 *   0x43e174  Singleton<T_SWFManager>::GetInstance
 *   0x497054  GP_Option::ExecuteSetGameData
 *   0x497108  GP_Option::InitOptions
 *   0x49739c  GP_Option::SetOptionsFromFlash
 *   0x51fb24  T_TextureHelper::CalcOverlayPixel
 *   0x60513c  T_SWFManager::SWFIsLoaded
 *   0x6070c4  T_SWFManager::SWFUpdate
 *   0x608a94  T_SWFManager::GetFx
 *   0x608e40  T_SWFManager::GetFxByByFlashFile
 *   0x65e794  CarControl::InitCarControlSettings
 *   0x7b60c4  RenderFX::Find
 *   0x7b6174  RenderFX::InvokeASCallback
 *   0x7b624c  RenderFX::SetMember(const char*, const char*, as_value&)
 *   0x7b6564  RenderFX::SetVisible
 *   0x7b6878  RenderFX::SetPosition
 *   0x7b69ac  RenderFX::SetText
 *   0x8cdf34  vox::DriverAndroid::_InitOSL
 *   0x8ce1c4  vox::DriverAndroid::_InitAT
 *   0x8cedd0  vox::DriverCallbackSourceInterface::SetDriverSampleRate
 *   0x8d1850  vox::DriverCallbackInterface::FillBuffer
 *   0xa7a99c  _PrinterLog1
 *   0xa7a9e4  _PrinterLog
 *   0xb38004  ALicenseCheck_InitLicense
 *   0xb38d54  ALicenseCheck_ValidateLicense
 */
#define FN_GET_IMEI              0x42cd90u
#define FN_ASVAL_DTOR            0x431470u
#define FN_ASVAL_CTOR_STR        0x431494u
#define FN_ASVAL_CTOR_DEF        0x438a90u
#define FN_CUST_CTRL_EV          0x43d184u
#define FN_DIM2D_INT_CTOR        0x43d604u
#define FN_SWFMGR_INST           0x43e174u
#define FN_ASVAL_CTOR_BOOL       0x450520u
#define FN_ASVAL_CTOR_DBL        0x470a98u
#define FN_GP_OPT_SETDATA        0x497054u
#define FN_GP_OPT_INIT           0x497108u
#define FN_GP_OPT_FROM_FLASH     0x49739cu
#define FN_DEV_SETUP_GAME        0x4d014cu
#define FN_IS_LOWRES_PLAT        0x50ca98u
#define FN_IS_LOWRES_SCREEN      0x50cb3cu
#define FN_CALC_OVERLAY          0x51fb24u
#define FN_DRV_SET_FOG_START_END 0x542bb0u
#define FN_SWFMGR_IS_LOADED      0x60513cu
#define FN_SWFMGR_UPDATE         0x6070c4u
#define FN_SWFMGR_GET_FX         0x608a94u
#define FN_SWFMGR_GET_FX_BY_FILE 0x608e40u
#define FN_TRK_GET_FAR_CLIP      0x60cc60u
#define FN_CAR_INIT_SETTINGS     0x65e794u
#define FN_IS_USING_LOWRES_TX    0x6a8a8cu
#define FN_POSTFX_CTOR           0x6cead8u
#define FN_RFX_PRINTF            0x727a54u
#define FN_ASVAL_DROP_REFS       0x7870ccu
#define FN_ASVAL_SET_CPP_FN      0x7872b0u
#define FN_RFX_TRACE_HIER        0x7b0ba8u
#define FN_RFX_FIND              0x7b60c4u
#define FN_RFX_INVOKE            0x7b6174u
#define FN_RFX_SET_MEMBER        0x7b624cu
#define FN_RFX_SET_VISIBLE       0x7b6564u
#define FN_RFX_SET_POS           0x7b6878u
#define FN_RFX_SET_TEXT          0x7b69acu
#define FN_VOX_INIT_OSL          0x8cdf34u
#define FN_VOX_INIT_AT           0x8ce1c4u
#define FN_VOX_SET_RATE          0x8cedd0u
#define FN_VOX_FILL_BUFFER       0x8d1850u
#define FN_PRINTER_LOG1          0xa7a99cu
#define FN_PRINTER_LOG           0xa7a9e4u
#define FN_INIT_LICENSE          0xb38004u
#define FN_VALIDATE_LICENSE      0xb38d54u

/* Synthetic guest stub addresses dispatched cleanly via dispatch.c -> call_override */
#define PC_BTN_COUNT             10u
#define STUB_PC_OPEN_BTN         0x0151A000u
#define STUB_PC_BACK_BTN         0x0151A004u
#define STUB_PC_BTN_BASE         0x0151A010u
#define STUB_PC_BTN_END          (STUB_PC_BTN_BASE + PC_BTN_COUNT * 4u)

#define PV_BTN_COUNT             8u
#define STUB_PV_OPEN_BTN         0x0151A100u
#define STUB_PV_BACK_BTN         0x0151A104u
#define STUB_PV_BTN_BASE         0x0151A110u
#define STUB_PV_BTN_END          (STUB_PV_BTN_BASE + PV_BTN_COUNT * 4u)

/* Dedicated scratch region for AS callback arg vectors / strings */
#define SCRATCH_STACK_TOP        0x01FC0000u /* note audio uses <=0x01FC0000 down; Flash runs on main thread stack */

#ifdef _WIN32
#define AUDIO_BUFFERS 6
#define AUDIO_FRAMES  1024u
#define AUDIO_BUF_ADDR 0x1220000u

static HWAVEOUT g_wave = NULL;
static WAVEHDR g_hdr[AUDIO_BUFFERS];
static short *g_pcm[AUDIO_BUFFERS];
static volatile int g_audio_running = 0;
static HANDLE g_audio_thread = NULL;
static uint8_t *g_audio_mem = NULL;
static uint32_t g_audio_drv = 0;
static uint32_t g_audio_buf_count = 0;
static uint32_t g_audio_nonzero_bufs = 0;
static int g_audio_peak = 0;

static DWORD WINAPI audio_pump(LPVOID unused) {
    (void)unused;
    Cpu *cpu = (Cpu *)calloc(1, sizeof(Cpu));
    if (!cpu) return 1;
    int idx = 0;
    int trace = getenv("ASPHALT6_AUDIO_TRACE") != NULL;
    while (g_audio_running && g_wave && g_audio_mem && g_audio_drv) {
        WAVEHDR *h = &g_hdr[idx];
        while ((h->dwFlags & WHDR_INQUEUE) && g_audio_running) {
            Sleep(2);
        }
        if (!g_audio_running) break;

        memset(g_audio_mem + AUDIO_BUF_ADDR, 0, AUDIO_FRAMES * 4u);
        memset(cpu, 0, sizeof(*cpu));
        cpu->r0 = g_audio_drv;
        cpu->r1 = AUDIO_BUF_ADDR;
        cpu->r2 = AUDIO_FRAMES;
        cpu->sp = 0x01FC0000u; /* dedicated audio stack below 0x02000000 heap */
        cpu->lr = 0xDEADBEE0u;
        call_target(cpu, g_audio_mem, FN_VOX_FILL_BUFFER);

        memcpy(g_pcm[idx], g_audio_mem + AUDIO_BUF_ADDR, AUDIO_FRAMES * 4u);
        int buf_peak = 0;
        for (uint32_t s = 0; s < AUDIO_FRAMES * 2u; s++) {
            int v = g_pcm[idx][s];
            if (v < 0) v = -v;
            if (v > buf_peak) buf_peak = v;
        }
        g_audio_buf_count++;
        if (buf_peak > 0) g_audio_nonzero_bufs++;
        if (buf_peak > g_audio_peak) g_audio_peak = buf_peak;
        if (trace && (g_audio_buf_count % 25u == 0u || (buf_peak > 0 && g_audio_nonzero_bufs <= 3u))) {
            fprintf(stderr, "audio_trace: bufs=%u nonzero=%u buf_peak=%d max_peak=%d\n",
                    g_audio_buf_count, g_audio_nonzero_bufs, buf_peak, g_audio_peak);
        }
        waveOutWrite(g_wave, h, sizeof(*h));
        idx = (idx + 1) % AUDIO_BUFFERS;
    }
    free(cpu);
    return 0;
}

static void audio_start(uint8_t *mem, uint32_t drv) {
    if (g_audio_thread) return;
    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = 44100;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = 44100u * 4u;
    if (waveOutOpen(&g_wave, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        fprintf(stderr, "audio: waveOutOpen failed\n");
        return;
    }
    for (int i = 0; i < AUDIO_BUFFERS; i++) {
        g_pcm[i] = (short *)calloc(AUDIO_FRAMES, 4);
        memset(&g_hdr[i], 0, sizeof(g_hdr[i]));
        g_hdr[i].lpData = (LPSTR)g_pcm[i];
        g_hdr[i].dwBufferLength = AUDIO_FRAMES * 4u;
        waveOutPrepareHeader(g_wave, &g_hdr[i], sizeof(g_hdr[i]));
    }
    g_audio_mem = mem;
    g_audio_drv = drv;
    g_audio_running = 1;
    g_audio_thread = CreateThread(NULL, 0, audio_pump, NULL, 0, NULL);
    fprintf(stderr, "audio: WinMM waveOut started at 44100 Hz (drv=0x%08x)\n", drv);
}
#endif

/* ---------------- RenderFX / gameswf Flash Injection Helpers ---------------- */
static void init_sub_cpu(Cpu *sub, uint32_t sp) {
    memset(sub, 0, sizeof(*sub));
    sub->sp = sp & ~7u;
    sub->lr = 0xDEADBEE0u;
    sub->fpscr = 0x01000000u;
}

static int ok_ptr(uint32_t addr, uint32_t sz) {
    return addr >= 0x01350000u && sz <= guest_mem_size && addr <= guest_mem_size - sz;
}

static uint32_t push_cstr(uint8_t *mem, const char *s, uint32_t *sp_cur) {
    size_t len = strlen(s) + 1u;
    uint32_t aligned = (uint32_t)((len + 7u) & ~7u);
    *sp_cur -= aligned;
    uint32_t addr = *sp_cur;
    if (guest_ok(addr, (uint32_t)len)) memcpy(mem + addr, s, len);
    return addr;
}

static void gs_val_init_undef(uint8_t *mem, uint32_t val, uint32_t sp_work) {
    Cpu sub;
    init_sub_cpu(&sub, sp_work);
    sub.r0 = val;
    call_target(&sub, mem, FN_ASVAL_CTOR_DEF);
}

static void gs_val_fini(uint8_t *mem, uint32_t val, uint32_t sp_work) {
    Cpu sub;
    init_sub_cpu(&sub, sp_work);
    sub.r0 = val;
    call_target(&sub, mem, FN_ASVAL_DTOR);
}

static void gs_val_ctor_str(uint8_t *mem, uint32_t val, uint32_t cstr_addr, uint32_t sp_work) {
    Cpu sub;
    init_sub_cpu(&sub, sp_work);
    sub.r0 = val;
    sub.r1 = cstr_addr;
    call_target(&sub, mem, FN_ASVAL_CTOR_STR);
}

static void gs_val_ctor_dbl(uint8_t *mem, uint32_t val, double d, uint32_t sp_work) {
    uint64_t bits = 0;
    memcpy(&bits, &d, 8u);
    Cpu sub;
    init_sub_cpu(&sub, sp_work);
    sub.r0 = val;
    sub.r2 = (uint32_t)(bits & 0xFFFFFFFFu);
    sub.r3 = (uint32_t)(bits >> 32);
    call_target(&sub, mem, FN_ASVAL_CTOR_DBL);
}

static void gs_val_ctor_bool(uint8_t *mem, uint32_t val, int b, uint32_t sp_work) {
    Cpu sub;
    init_sub_cpu(&sub, sp_work);
    sub.r0 = val;
    sub.r1 = b ? 1u : 0u;
    call_target(&sub, mem, FN_ASVAL_CTOR_BOOL);
}

static void gs_val_ctor_cpp_fn(uint8_t *mem, uint32_t val, uint32_t fn_addr, uint32_t sp_work) {
    gs_val_init_undef(mem, val, sp_work);
    Cpu sub;
    init_sub_cpu(&sub, sp_work);
    sub.r0 = val;
    sub.r1 = fn_addr;
    call_target(&sub, mem, FN_ASVAL_SET_CPP_FN);
}

static uint32_t rfx_find(uint8_t *mem, uint32_t fx, const char *path, uint32_t sp_top) {
    uint32_t sp = sp_top;
    uint32_t p_path = push_cstr(mem, path, &sp);
    Cpu sub;
    init_sub_cpu(&sub, sp - 0x40u);
    sub.r0 = fx;
    sub.r1 = p_path;
    call_target(&sub, mem, FN_RFX_FIND);
    return sub.r0;
}

static int rfx_is_visible(uint8_t *mem, uint32_t fx, const char *path, uint32_t sp_top) {
    uint32_t ch = rfx_find(mem, fx, path, sp_top);
    if (!ok_ptr(ch, 0xA0u)) return 0;
    return mem[ch + 0x9bu] != 0u ? 1 : 0;
}

static void rfx_set_visible(uint8_t *mem, uint32_t fx, const char *path, int vis, uint32_t sp_top) {
    uint32_t sp = sp_top;
    uint32_t p_path = push_cstr(mem, path, &sp);
    Cpu sub;
    init_sub_cpu(&sub, sp - 0x40u);
    sub.r0 = fx;
    sub.r1 = p_path;
    sub.r2 = vis ? 1u : 0u;
    call_target(&sub, mem, FN_RFX_SET_VISIBLE);
}

static void rfx_set_member_val(uint8_t *mem, uint32_t fx, const char *path, const char *key,
                               uint32_t val_addr, uint32_t sp_top) {
    uint32_t sp = sp_top;
    uint32_t p_path = push_cstr(mem, path, &sp);
    uint32_t p_key  = push_cstr(mem, key,  &sp);
    Cpu sub;
    init_sub_cpu(&sub, sp - 0x40u);
    sub.r0 = fx;
    sub.r1 = p_path;
    sub.r2 = p_key;
    sub.r3 = val_addr;
    call_target(&sub, mem, FN_RFX_SET_MEMBER);
}

static void rfx_set_num(uint8_t *mem, uint32_t fx, const char *path, const char *key,
                        double d, uint32_t sp_top) {
    uint32_t sp = sp_top - 16u;
    uint32_t aval = sp;
    uint32_t wk = sp - 0x40u;
    gs_val_ctor_dbl(mem, aval, d, wk);
    rfx_set_member_val(mem, fx, path, key, aval, wk - 0x40u);
    gs_val_fini(mem, aval, wk);
}

static void rfx_set_bool(uint8_t *mem, uint32_t fx, const char *path, const char *key,
                         int b, uint32_t sp_top) {
    uint32_t sp = sp_top - 16u;
    uint32_t aval = sp;
    uint32_t wk = sp - 0x40u;
    gs_val_ctor_bool(mem, aval, b, wk);
    rfx_set_member_val(mem, fx, path, key, aval, wk - 0x40u);
    gs_val_fini(mem, aval, wk);
}

static void rfx_set_str(uint8_t *mem, uint32_t fx, const char *path, const char *key,
                        const char *s, uint32_t sp_top) {
    uint32_t sp = sp_top;
    uint32_t cs = push_cstr(mem, s, &sp);
    sp -= 16u;
    uint32_t aval = sp;
    uint32_t wk = sp - 0x40u;
    gs_val_ctor_str(mem, aval, cs, wk);
    rfx_set_member_val(mem, fx, path, key, aval, wk - 0x40u);
    gs_val_fini(mem, aval, wk);
}

static void rfx_set_cpp_fn(uint8_t *mem, uint32_t fx, const char *path, const char *key,
                           uint32_t fn_addr, uint32_t sp_top) {
    uint32_t sp = sp_top - 16u;
    uint32_t aval = sp;
    uint32_t wk = sp - 0x40u;
    gs_val_ctor_cpp_fn(mem, aval, fn_addr, wk);
    rfx_set_member_val(mem, fx, path, key, aval, wk - 0x40u);
    gs_val_fini(mem, aval, wk);
}

static void rfx_set_text_html(uint8_t *mem, uint32_t fx, const char *path, const char *html,
                              uint32_t sp_top) {
    rfx_set_bool(mem, fx, path, "html", 1, sp_top);
    rfx_set_str(mem, fx, path, "htmlText", html, sp_top);
}

static void rfx_invoke(uint8_t *mem, uint32_t fx, const char *path, const char *method,
                       uint32_t argv_addr, int argc, uint32_t sp_top) {
    uint32_t sp = sp_top;
    uint32_t p_path = push_cstr(mem, path, &sp);
    uint32_t p_meth = push_cstr(mem, method, &sp);
    sp = (sp - 16u) & ~7u;
    st4(mem, sp + 0u, (uint32_t)argc);
    Cpu sub;
    memset(&sub, 0, sizeof(sub));
    sub.sp = sp;
    sub.lr = 0xDEADBEE0u;
    sub.fpscr = 0x01000000u;
    sub.r0 = fx;
    sub.r1 = p_path;
    sub.r2 = p_meth;
    sub.r3 = argv_addr;
    call_target(&sub, mem, FN_RFX_INVOKE);
}

static void play_flash_sfx(uint8_t *mem, uint32_t fx, const char *sfx, uint32_t sp_top) {
    uint32_t sp = sp_top;
    uint32_t cs = push_cstr(mem, sfx, &sp);
    sp -= 16u;
    uint32_t arg = sp;
    uint32_t wk = sp - 0x40u;
    gs_val_ctor_str(mem, arg, cs, wk);
    rfx_invoke(mem, fx, "_root", "playSound", arg, 1, wk - 0x40u);
    gs_val_fini(mem, arg, wk);
}

/* Locate active SWF containing the given component container (Main Menu or IGM Pause) */
static uint32_t find_menu_fx(uint8_t *mem, const char *container_path, uint32_t sp_top, int *out_is_igm) {
    Cpu s;
    init_sub_cpu(&s, sp_top);
    call_target(&s, mem, FN_SWFMGR_INST);
    uint32_t mgr = s.r0;
    if (!ok_ptr(mgr, 0x40u)) return 0u;

    /* T_SWFManager stores exactly 6 slots (state[6] at +0x04, RenderFX*[6] at +0x1c). */
    for (uint32_t slot = 0u; slot < 6u; slot++) {
        init_sub_cpu(&s, sp_top);
        s.r0 = mgr; s.r1 = slot;
        call_target(&s, mem, FN_SWFMGR_IS_LOADED);
        if (!s.r0) continue;

        init_sub_cpu(&s, sp_top);
        s.r0 = mgr; s.r1 = slot;
        call_target(&s, mem, FN_SWFMGR_GET_FX);
        uint32_t fx = s.r0;
        if (!ok_ptr(fx, 0x60u)) continue;
        uint32_t p40 = ld4(mem, fx + 0x40u);
        if (!ok_ptr(p40, 8u)) continue;

        if (rfx_find(mem, fx, container_path, sp_top - 0x40u)) {
            if (out_is_igm) {
                *out_is_igm = rfx_find(mem, fx, "_root.menu_custom_controls", sp_top - 0x40u) ? 1 : 0;
            }
            return fx;
        }
    }
    return 0u;
}

static uint32_t find_controls_fx(uint8_t *mem, uint32_t sp_top, int *out_is_igm) {
    return find_menu_fx(mem, "_root.menu_controls.component_controls", sp_top, out_is_igm);
}

static uint32_t find_video_fx(uint8_t *mem, uint32_t sp_top, int *out_is_igm) {
    return find_menu_fx(mem, "_root.menu_video.component_video", sp_top, out_is_igm);
}

/* ---------------- PC CONTROLS UI Builder & Sync ---------------- */
static int g_pc_subscreen = 0;
static uint32_t g_last_fx = 0;
static int g_was_ctrl_vis = 0;
static int g_ctrl_frames = 0;
static int g_pc_open_frames = 0;
static int g_prev_cap_act = -1;
static int g_prev_pad_conn = -1;
static uint8_t g_stock_ctrl_vis[24];

static const char *const k_stock_ctrl_nodes[] = {
    "_root.menu_controls.component_controls.display_controls",
    "_root.menu_controls.component_controls.txt_control_btn1",
    "_root.menu_controls.component_controls.txt_control_btn2",
    "_root.menu_controls.component_controls.txt_control_btn3",
    "_root.menu_controls.component_controls.txt_control_btn4",
    "_root.menu_controls.component_controls.txt_control_btn5",
    "_root.menu_controls.component_controls.txt_control_btn6",
    "_root.menu_controls.component_controls.txt_control_btn7",
    "_root.menu_controls.component_controls.txt_control_btn8",
    "_root.menu_controls.component_controls.txt_control_btn9",
    "_root.menu_controls.component_controls.txt_control_btn10",
    "_root.menu_controls.component_controls.txt_control_btn11",
    "_root.menu_controls.component_controls.txt_control_btn12",
    "_root.menu_controls.component_controls.txt_control_btn13",
    "_root.menu_controls.component_controls.value_auto_accelerate",
    "_root.menu_controls.component_controls.value_controls",
    "_root.menu_controls.component_controls.txt_auto_accelerate",
    "_root.menu_controls.component_controls.txt_controls",
    "_root.menu_controls.component_controls.btn_next",
    "_root.menu_controls.component_controls.btn_prev",
    "_root.menu_controls.component_controls.component_control_type",
    "_root.menu_controls.component_controls.custom_controls_btn",
    "_root.menu_controls.component_controls.btn_pc_controls",
    "_root.menu_controls.component_controls.back_btn"
};

static void format_btn_html(char *out, size_t cap, const char *text, const char *hex_color, int pt) {
    snprintf(out, cap,
             "<p align=\"center\"><font face=\"Arial\" size=\"%d\" color=\"%s\"><b>%s</b></font></p>",
             pt, hex_color, text);
}

/* Attach and configure an exported Gameloft SimpleButton (btn_main in main_menu_option,
 * no_btn in igMenu) centered at (cx, cy) with desired size (w, h) in container space. */
static void attach_pc_button_at(uint8_t *mem, uint32_t fx, const char *parent_path, int is_igm,
                                const char *inst_name, double depth, double cx, double cy,
                                double w, double h, uint32_t stub_addr, uint32_t sp_top) {
    char p_btn[160], p_icon[176], p_lbl[176], p_txt[192];
    snprintf(p_btn,  sizeof(p_btn),  "%s.%s", parent_path, inst_name);
    snprintf(p_icon, sizeof(p_icon), "%s.mc_icon", p_btn);
    snprintf(p_lbl,  sizeof(p_lbl),  "%s.mc_label", p_btn);
    snprintf(p_txt,  sizeof(p_txt),  "%s.%s", p_lbl, is_igm ? "tf" : "txt_label");

    if (!rfx_find(mem, fx, p_btn, sp_top)) {
        uint32_t sp = sp_top;
        uint32_t cid = push_cstr(mem, is_igm ? "no_btn" : "btn_main", &sp);
        uint32_t cin = push_cstr(mem, inst_name, &sp);
        sp -= 48u;
        uint32_t args = sp;
        uint32_t wk = sp - 0x80u;
        gs_val_ctor_str(mem, args + 0u,  cid, wk);
        gs_val_ctor_str(mem, args + 12u, cin, wk);
        gs_val_ctor_dbl(mem, args + 24u, depth, wk);
        rfx_invoke(mem, fx, parent_path, "attachMovie", args, 3, wk - 0x40u);
        gs_val_fini(mem, args + 0u,  wk);
        gs_val_fini(mem, args + 12u, wk);
        gs_val_fini(mem, args + 24u, wk);
    }

    if (is_igm) {
        double sx = (w / 336.0) * 100.0;
        double sy = (h / 82.0)  * 100.0;
        rfx_set_num(mem, fx, p_btn, "_xscale", sx, sp_top);
        rfx_set_num(mem, fx, p_btn, "_yscale", sy, sp_top);
        rfx_set_num(mem, fx, p_btn, "_x", cx - 996.0 * (sx / 100.0), sp_top);
        rfx_set_num(mem, fx, p_btn, "_y", cy - 506.0 * (sy / 100.0), sp_top);
    } else {
        double sx = (w / 394.0) * 100.0;
        double sy = (h / 259.0) * 100.0;
        rfx_set_visible(mem, fx, p_icon, 0, sp_top);
        rfx_set_bool(mem, fx, p_btn, "no_icon", 1, sp_top);
        rfx_set_num(mem, fx, p_btn, "_xscale", sx, sp_top);
        rfx_set_num(mem, fx, p_btn, "_yscale", sy, sp_top);
        rfx_set_num(mem, fx, p_btn, "_x", cx, sp_top);
        rfx_set_num(mem, fx, p_btn, "_y", cy, sp_top);
        /* Keep label centered inside btn_main glass card (visible body y ~ +90..+280 in local coords) */
        double inv_sx = (sx > 1.0) ? (10000.0 / sx) : 100.0;
        double inv_sy = (sy > 1.0) ? (10000.0 / sy) : 100.0;
        rfx_set_visible(mem, fx, p_lbl, 1, sp_top);
        rfx_set_num(mem, fx, p_lbl, "_alpha", 100.0, sp_top);
        rfx_set_num(mem, fx, p_lbl, "_xscale", inv_sx, sp_top);
        rfx_set_num(mem, fx, p_lbl, "_yscale", inv_sy, sp_top);
        double lbl_x = (w < 210.0) ? -48.0 : ((w < 260.0) ? -95.0 : -135.0);
        rfx_set_num(mem, fx, p_lbl, "_x", lbl_x, sp_top);
        rfx_set_num(mem, fx, p_lbl, "_y", (h < 68.0) ? 205.0 : (230.0 - 15.0 * (inv_sy / 100.0)), sp_top);
        rfx_set_bool(mem, fx, p_txt, "wordWrap", 0, sp_top);
    }
    rfx_set_bool(mem, fx, p_btn, "disabled", 0, sp_top);
    rfx_set_cpp_fn(mem, fx, p_btn, "onUp", stub_addr, sp_top);
    rfx_set_cpp_fn(mem, fx, p_btn, "onRelease", stub_addr, sp_top);
}

static void attach_pc_button(uint8_t *mem, uint32_t fx, int is_igm, const char *inst_name,
                             double depth, double cx, double cy, double w, double h,
                             uint32_t stub_addr, uint32_t sp_top) {
    attach_pc_button_at(mem, fx, "_root.menu_controls.component_controls", is_igm, inst_name,
                        depth, cx, cy, w, h, stub_addr, sp_top);
}

static void set_pc_button_label_at(uint8_t *mem, uint32_t fx, const char *parent_path, int is_igm,
                                   const char *inst_name, const char *text, const char *color,
                                   int pt, uint32_t sp_top) {
    char p_btn[160], p_txt[192], html[384];
    snprintf(p_btn, sizeof(p_btn), "%s.%s", parent_path, inst_name);
    snprintf(p_txt, sizeof(p_txt), "%s.mc_label.%s", p_btn, is_igm ? "tf" : "txt_label");
    rfx_set_str(mem, fx, p_btn, "label", text, sp_top);
    {
        uint32_t sp = sp_top;
        uint32_t cs = push_cstr(mem, text, &sp);
        sp -= 16u;
        uint32_t arg = sp;
        uint32_t wk = sp - 0x40u;
        gs_val_ctor_str(mem, arg, cs, wk);
        rfx_invoke(mem, fx, p_btn, "setLabel", arg, 1, wk - 0x40u);
        gs_val_fini(mem, arg, wk);
    }
    rfx_set_bool(mem, fx, p_txt, "wordWrap", 0, sp_top);
    format_btn_html(html, sizeof(html), text, color, pt);
    rfx_set_text_html(mem, fx, p_txt, html, sp_top);
}

static void set_pc_button_label(uint8_t *mem, uint32_t fx, int is_igm, const char *inst_name,
                                const char *text, const char *color, int pt, uint32_t sp_top) {
    set_pc_button_label_at(mem, fx, "_root.menu_controls.component_controls", is_igm, inst_name,
                           text, color, pt, sp_top);
}

static void ensure_entry_button(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    if (g_pc_subscreen) return;
    double cy = is_igm ? 120.0 : 195.0;
    attach_pc_button(mem, fx, is_igm, "btn_pc_controls", 250.0, 760.0, cy, 235.0, 74.0,
                     STUB_PC_OPEN_BTN, sp_top);
    rfx_set_visible(mem, fx, "_root.menu_controls.component_controls.btn_pc_controls", 1, sp_top);
    set_pc_button_label(mem, fx, is_igm, "btn_pc_controls", "PC CONTROLS", "#66E0FF", 18, sp_top);
}

static void update_pc_subscreen_labels(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    char label[128], banner[160];

    controls_format_device_status(label, sizeof(label));
    snprintf(banner, sizeof(banner), "PC CONTROLS | %.18s", label);
    set_pc_button_label(mem, fx, is_igm, "pc_hdr_status", banner, "#FFCC00", 14, sp_top);
    set_pc_button_label(mem, fx, is_igm, "pc_btn_back", "BACK", "#FFFFFF", 17, sp_top);

    for (unsigned i = 0; i < PC_BTN_COUNT; i++) {
        char inst[32];
        snprintf(inst, sizeof(inst), "pc_btn_%u", i);
        int capturing = (i < PC_ACT_COUNT && controls_capturing_action() == (int)i);
        if (i < PC_ACT_COUNT) {
            controls_format_button_label((PcAction)i, label, sizeof(label));
        } else if (i == 7u) {
            snprintf(label, sizeof(label), "AUTO-ACCEL: %s", controls_get_auto_accel() ? "ON" : "OFF");
        } else if (i == 8u) {
            snprintf(label, sizeof(label), "ANALOG DEADZONE: %d%%", controls_get_deadzone());
        } else {
            snprintf(label, sizeof(label), "RESET TO DEFAULTS");
        }
        set_pc_button_label(mem, fx, is_igm, inst, label,
                            capturing ? "#FFCC00" : "#FFFFFF", capturing ? 15 : 16, sp_top);
    }
}

static void open_pc_subscreen(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    g_pc_subscreen = 1;
    g_pc_open_frames = 0;
    size_t n_nodes = sizeof(k_stock_ctrl_nodes) / sizeof(k_stock_ctrl_nodes[0]);
    for (size_t i = 0; i < n_nodes; i++) {
        g_stock_ctrl_vis[i] = rfx_is_visible(mem, fx, k_stock_ctrl_nodes[i], sp_top) ? 1u : 0u;
        rfx_set_visible(mem, fx, k_stock_ctrl_nodes[i], 0, sp_top);
    }

    double hdr_cx = is_igm ? 365.0 : 290.0;
    double hdr_w  = is_igm ? 460.0 : 660.0;
    attach_pc_button(mem, fx, is_igm, "pc_hdr_status", 238.0, hdr_cx, -4.0, hdr_w, 66.0,
                     0u, sp_top);
    rfx_set_visible(mem, fx, "_root.menu_controls.component_controls.pc_hdr_status", 1, sp_top);
    rfx_set_bool(mem, fx, "_root.menu_controls.component_controls.pc_hdr_status", "disabled", 1, sp_top);

    attach_pc_button(mem, fx, is_igm, "pc_btn_back", 240.0, 750.0, -4.0, 185.0, 66.0,
                     STUB_PC_BACK_BTN, sp_top);
    rfx_set_visible(mem, fx, "_root.menu_controls.component_controls.pc_btn_back", 1, sp_top);

    for (unsigned i = 0; i < PC_BTN_COUNT; i++) {
        char inst[32], p_btn[128];
        snprintf(inst, sizeof(inst), "pc_btn_%u", i);
        snprintf(p_btn, sizeof(p_btn), "_root.menu_controls.component_controls.%s", inst);
        int col = (int)(i & 1u);
        int row = (int)(i >> 1u);
        double cx = col ? 515.0 : 95.0;
        double cy = 68.0 + (double)row * 82.0;
        attach_pc_button(mem, fx, is_igm, inst, 200.0 + (double)i, cx, cy, 385.0, 72.0,
                         STUB_PC_BTN_BASE + i * 4u, sp_top);
        rfx_set_visible(mem, fx, p_btn, 1, sp_top);
    }
    update_pc_subscreen_labels(mem, fx, is_igm, sp_top);
}

static void close_pc_subscreen(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    controls_cancel_capture();
    g_pc_subscreen = 0;
    g_pc_open_frames = 0;
    g_ctrl_frames = 0;

    rfx_set_visible(mem, fx, "_root.menu_controls.component_controls.pc_hdr_status", 0, sp_top);
    rfx_set_visible(mem, fx, "_root.menu_controls.component_controls.pc_btn_back", 0, sp_top);
    for (unsigned i = 0; i < PC_BTN_COUNT; i++) {
        char p_btn[128];
        snprintf(p_btn, sizeof(p_btn), "_root.menu_controls.component_controls.pc_btn_%u", i);
        rfx_set_visible(mem, fx, p_btn, 0, sp_top);
    }

    size_t n_nodes = sizeof(k_stock_ctrl_nodes) / sizeof(k_stock_ctrl_nodes[0]);
    for (size_t i = 0; i < n_nodes; i++) {
        rfx_set_visible(mem, fx, k_stock_ctrl_nodes[i], g_stock_ctrl_vis[i] ? 1 : 0, sp_top);
    }
    if (rfx_is_visible(mem, fx, "_root.menu_controls", sp_top)) {
        ensure_entry_button(mem, fx, is_igm, sp_top);
    }
}

static void tick_pc_controls_ui(Cpu *c, uint8_t *mem) {
    uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
    int is_igm = 0;
    uint32_t fx = find_controls_fx(mem, sp_top, &is_igm);
    if (!fx) {
        if (g_pc_subscreen) {
            controls_cancel_capture();
            g_pc_subscreen = 0;
        }
        g_was_ctrl_vis = 0;
        g_ctrl_frames = 0;
        g_last_fx = 0;
        return;
    }

    int vis = rfx_is_visible(mem, fx, "_root.menu_controls", sp_top);
    if (vis && rfx_find(mem, fx, "_root.menu_controls.component_controls", sp_top)) {
        g_last_fx = fx;
        if (g_pc_subscreen) {
            int cap_now = controls_capturing_action();
            int pad_now = controls_gamepad_connected();
            if (g_pc_open_frames == 2 || g_pc_open_frames == 6) {
                /* Re-apply after Gameloft SimpleButton DoInitAction finishes frame-1 setup */
                update_pc_subscreen_labels(mem, fx, is_igm, sp_top);
            } else if (controls_consume_ui_dirty() || cap_now != g_prev_cap_act || pad_now != g_prev_pad_conn) {
                if (g_prev_cap_act >= 0 && cap_now < 0) {
                    play_flash_sfx(mem, fx, "SFX_MENU_CONFIRM_2", sp_top);
                }
                update_pc_subscreen_labels(mem, fx, is_igm, sp_top);
            }
            g_prev_cap_act = cap_now;
            g_prev_pad_conn = pad_now;
            g_pc_open_frames++;
        } else {
            if (!g_was_ctrl_vis || g_ctrl_frames == 4 || g_ctrl_frames == 12) {
                ensure_entry_button(mem, fx, is_igm, sp_top);
            }
            g_ctrl_frames++;
        }
    } else {
        if (g_was_ctrl_vis && g_pc_subscreen) {
            close_pc_subscreen(mem, fx, is_igm, sp_top);
        }
        controls_cancel_capture();
        g_pc_subscreen = 0;
        g_ctrl_frames = 0;
        g_pc_open_frames = 0;
        g_prev_cap_act = -1;
    }
    g_was_ctrl_vis = vis;
}

/* ---------------- PC VIDEO UI Builder & Sync ---------------- */
#define PV_CONTAINER "_root.menu_video.component_video"
static int g_pv_subscreen = 0;
static int g_was_vid_vis = 0;
static int g_vid_frames = 0;
static int g_pv_open_frames = 0;
static int g_vid_restart_note = 0;
static uint8_t g_stock_vid_vis[8];

static const char *const k_stock_vid_nodes[] = {
    "_root.menu_video.component_video.component_camera",
    "_root.menu_video.component_video.txt_units",
    "_root.menu_video.component_video.txt_kmh",
    "_root.menu_video.component_video.txt_mph",
    "_root.menu_video.component_video.txt_camera",
    "_root.menu_video.component_video.component_slider_OnOff_units",
    "_root.menu_video.component_video.btn_pc_video",
    "_root.menu_video.component_video.back_btn"
};

static void ensure_video_entry_button(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    if (g_pv_subscreen) return;
    double cx = is_igm ? 330.0 : 740.0;
    double cy = is_igm ? -145.0 : 120.0;
    attach_pc_button_at(mem, fx, PV_CONTAINER, is_igm, "btn_pc_video", 250.0, cx, cy, 225.0, 74.0,
                        STUB_PV_OPEN_BTN, sp_top);
    rfx_set_visible(mem, fx, PV_CONTAINER ".btn_pc_video", 1, sp_top);
    set_pc_button_label_at(mem, fx, PV_CONTAINER, is_igm, "btn_pc_video", "PC VIDEO", "#66E0FF", 18, sp_top);
}

static void update_pv_subscreen_labels(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    char label[128];
    const char *hdr = g_vid_restart_note ? "PC VIDEO | RESTART RES/MSAA"
                                         : "PC VIDEO | LIVE HD";
    set_pc_button_label_at(mem, fx, PV_CONTAINER, is_igm, "pv_hdr_status", hdr, "#FFCC00", 14, sp_top);
    set_pc_button_label_at(mem, fx, PV_CONTAINER, is_igm, "pv_btn_back", "BACK", "#FFFFFF", 17, sp_top);

    for (unsigned i = 0; i < PV_BTN_COUNT; i++) {
        char inst[32];
        snprintf(inst, sizeof(inst), "pv_btn_%u", i);
        switch (i) {
        case 0:
            snprintf(label, sizeof(label), "RESOLUTION: %s", video_res_label());
            break;
        case 1:
            snprintf(label, sizeof(label), "DISPLAY: %s",
                     video_get_fullscreen() ? "FULLSCREEN" : "WINDOWED");
            break;
        case 2:
            snprintf(label, sizeof(label), "QUALITY: %s", video_quality_label());
            break;
        case 3:
            snprintf(label, sizeof(label), "DRAW DIST: %s", video_draw_dist_label());
            break;
        case 4: {
            int ms = video_get_msaa();
            if (ms > 0) snprintf(label, sizeof(label), "ANTI-ALIAS: MSAA %dx", ms);
            else        snprintf(label, sizeof(label), "ANTI-ALIAS: OFF");
            break;
        }
        case 5: {
            int af = video_get_aniso();
            if (af > 0) snprintf(label, sizeof(label), "ANISOTROPIC: %dx", af);
            else        snprintf(label, sizeof(label), "ANISOTROPIC: OFF");
            break;
        }
        case 6:
            snprintf(label, sizeof(label), "CAR SHADOWS: %s",
                     video_get_mesh_shadow() ? "ON" : "OFF");
            break;
        default:
            snprintf(label, sizeof(label), "RESET VIDEO DEFAULTS");
            break;
        }
        set_pc_button_label_at(mem, fx, PV_CONTAINER, is_igm, inst, label, "#FFFFFF", 16, sp_top);
    }
}

static void open_pv_subscreen(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    g_pv_subscreen = 1;
    g_pv_open_frames = 0;
    size_t n_nodes = sizeof(k_stock_vid_nodes) / sizeof(k_stock_vid_nodes[0]);
    for (size_t i = 0; i < n_nodes; i++) {
        g_stock_vid_vis[i] = rfx_is_visible(mem, fx, k_stock_vid_nodes[i], sp_top) ? 1u : 0u;
        rfx_set_visible(mem, fx, k_stock_vid_nodes[i], 0, sp_top);
    }

    double ox = is_igm ? -410.0 : 0.0;
    double oy = is_igm ? -265.0 : 0.0;
    double hdr_cx = (is_igm ? 365.0 : 290.0) + ox;
    double hdr_w  = is_igm ? 460.0 : 660.0;
    attach_pc_button_at(mem, fx, PV_CONTAINER, is_igm, "pv_hdr_status", 238.0, hdr_cx, -4.0 + oy, hdr_w, 66.0,
                        0u, sp_top);
    rfx_set_visible(mem, fx, PV_CONTAINER ".pv_hdr_status", 1, sp_top);
    rfx_set_bool(mem, fx, PV_CONTAINER ".pv_hdr_status", "disabled", 1, sp_top);

    attach_pc_button_at(mem, fx, PV_CONTAINER, is_igm, "pv_btn_back", 240.0, 750.0 + ox, -4.0 + oy, 185.0, 66.0,
                        STUB_PV_BACK_BTN, sp_top);
    rfx_set_visible(mem, fx, PV_CONTAINER ".pv_btn_back", 1, sp_top);

    for (unsigned i = 0; i < PV_BTN_COUNT; i++) {
        char inst[32], p_btn[160];
        snprintf(inst, sizeof(inst), "pv_btn_%u", i);
        snprintf(p_btn, sizeof(p_btn), PV_CONTAINER ".%s", inst);
        int col = (int)(i & 1u);
        int row = (int)(i >> 1u);
        double cx = (col ? 515.0 : 95.0) + ox;
        double cy = (78.0 + (double)row * 86.0) + oy;
        attach_pc_button_at(mem, fx, PV_CONTAINER, is_igm, inst, 200.0 + (double)i, cx, cy, 385.0, 74.0,
                            STUB_PV_BTN_BASE + i * 4u, sp_top);
        rfx_set_visible(mem, fx, p_btn, 1, sp_top);
    }
    update_pv_subscreen_labels(mem, fx, is_igm, sp_top);
}

static void close_pv_subscreen(uint8_t *mem, uint32_t fx, int is_igm, uint32_t sp_top) {
    g_pv_subscreen = 0;
    g_pv_open_frames = 0;
    g_vid_frames = 0;

    rfx_set_visible(mem, fx, PV_CONTAINER ".pv_hdr_status", 0, sp_top);
    rfx_set_visible(mem, fx, PV_CONTAINER ".pv_btn_back", 0, sp_top);
    for (unsigned i = 0; i < PV_BTN_COUNT; i++) {
        char p_btn[160];
        snprintf(p_btn, sizeof(p_btn), PV_CONTAINER ".pv_btn_%u", i);
        rfx_set_visible(mem, fx, p_btn, 0, sp_top);
    }

    size_t n_nodes = sizeof(k_stock_vid_nodes) / sizeof(k_stock_vid_nodes[0]);
    for (size_t i = 0; i < n_nodes; i++) {
        rfx_set_visible(mem, fx, k_stock_vid_nodes[i], g_stock_vid_vis[i] ? 1 : 0, sp_top);
    }
    if (rfx_is_visible(mem, fx, "_root.menu_video", sp_top)) {
        ensure_video_entry_button(mem, fx, is_igm, sp_top);
    }
}

static void tick_pc_video_ui(Cpu *c, uint8_t *mem) {
    uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
    int is_igm = 0;
    uint32_t fx = find_video_fx(mem, sp_top, &is_igm);
    if (!fx) {
        g_pv_subscreen = 0;
        g_was_vid_vis = 0;
        g_vid_frames = 0;
        return;
    }

    int vis = rfx_is_visible(mem, fx, "_root.menu_video", sp_top);
    if (vis && rfx_find(mem, fx, PV_CONTAINER, sp_top)) {
        if (g_pv_subscreen) {
            if (g_pv_open_frames == 2 || g_pv_open_frames == 6 || video_consume_ui_dirty()) {
                update_pv_subscreen_labels(mem, fx, is_igm, sp_top);
            }
            g_pv_open_frames++;
        } else {
            if (!g_was_vid_vis || g_vid_frames == 4 || g_vid_frames == 12) {
                ensure_video_entry_button(mem, fx, is_igm, sp_top);
            }
            g_vid_frames++;
        }
    } else {
        if (g_was_vid_vis && g_pv_subscreen) {
            close_pv_subscreen(mem, fx, is_igm, sp_top);
        }
        g_pv_subscreen = 0;
        g_vid_frames = 0;
        g_pv_open_frames = 0;
    }
    g_was_vid_vis = vis;
}

static uint8_t *g_last_mem = NULL;
static int g_in_postfx_ctor = 0;

static int next_pow2_int(int v) {
    int p = 1;
    while (p < v && p < 4096) p <<= 1;
    return p;
}

static uint32_t g_hook_bitmap[0x10000u / 32u];
static int g_hook_ready = 0;

static void hook_init(void) {
    static const uint32_t addrs[] = {
        FN_GET_IMEI, FN_CUST_CTRL_EV, FN_DIM2D_INT_CTOR,
        FN_GP_OPT_SETDATA, FN_GP_OPT_INIT, FN_GP_OPT_FROM_FLASH,
        FN_DEV_SETUP_GAME, FN_IS_LOWRES_PLAT, FN_IS_LOWRES_SCREEN,
        FN_CALC_OVERLAY, FN_DRV_SET_FOG_START_END,
        FN_SWFMGR_UPDATE, FN_TRK_GET_FAR_CLIP, FN_CAR_INIT_SETTINGS, FN_IS_USING_LOWRES_TX,
        FN_POSTFX_CTOR,
        FN_RFX_PRINTF, FN_VOX_INIT_OSL, FN_VOX_INIT_AT,
        FN_PRINTER_LOG1, FN_PRINTER_LOG, FN_INIT_LICENSE, FN_VALIDATE_LICENSE,
        STUB_PC_OPEN_BTN,
        0x6cfa90u, 0x682328u, 0xa0f774u
    };
    for (size_t i = 0; i < sizeof(addrs) / sizeof(addrs[0]); i++) {
        uint32_t p = addrs[i] >> 16;
        g_hook_bitmap[p >> 5] |= 1u << (p & 31u);
    }
    g_hook_ready = 1;
}

extern int g_in_postfx_predraw;
static int g_in_colored_render = 0;

int call_override(Cpu *c, uint8_t *mem, uint32_t target) {
    if (!g_hook_ready) hook_init();
    uint32_t page = target >> 16;
    if (page >= 0x10000u || !(g_hook_bitmap[page >> 5] & (1u << (page & 31u)))) {
        return 0;
    }

    if (target == STUB_PC_OPEN_BTN) {
        uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
        int is_igm = 0;
        uint32_t fx = find_controls_fx(mem, sp_top, &is_igm);
        if (fx) {
            play_flash_sfx(mem, fx, "SFX_MENU_CONFIRM_2", sp_top);
            open_pc_subscreen(mem, fx, is_igm, sp_top);
        }
        return 1;
    }

    if (target == STUB_PC_BACK_BTN) {
        uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
        int is_igm = 0;
        uint32_t fx = find_controls_fx(mem, sp_top, &is_igm);
        if (fx) {
            play_flash_sfx(mem, fx, "SFX_MENU_BACK", sp_top);
            close_pc_subscreen(mem, fx, is_igm, sp_top);
        }
        return 1;
    }

    if (target >= STUB_PC_BTN_BASE && target < STUB_PC_BTN_END) {
        unsigned idx = (target - STUB_PC_BTN_BASE) / 4u;
        uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
        int is_igm = 0;
        uint32_t fx = find_controls_fx(mem, sp_top, &is_igm);
        if (idx < PC_ACT_COUNT) {
            if (fx) play_flash_sfx(mem, fx, "SFX_MENU_CONFIRM_2", sp_top);
            controls_begin_capture((PcAction)idx);
            g_prev_cap_act = (int)idx;
        } else if (idx == 7u) {
            controls_cancel_capture();
            if (fx) play_flash_sfx(mem, fx, "SFX_MENU_OPTION_BROWSE_1", sp_top);
            controls_set_auto_accel(!controls_get_auto_accel());
        } else if (idx == 8u) {
            controls_cancel_capture();
            if (fx) play_flash_sfx(mem, fx, "SFX_MENU_OPTION_BROWSE_1", sp_top);
            controls_cycle_deadzone();
        } else if (idx == 9u) {
            controls_cancel_capture();
            if (fx) play_flash_sfx(mem, fx, "SFX_MENU_CONFIRM_2", sp_top);
            controls_reset_defaults();
            controls_save();
        }
        if (fx && g_pc_subscreen) update_pc_subscreen_labels(mem, fx, is_igm, sp_top);
        return 1;
    }

    if (target == STUB_PV_OPEN_BTN) {
        uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
        int is_igm = 0;
        uint32_t fx = find_video_fx(mem, sp_top, &is_igm);
        if (fx) {
            play_flash_sfx(mem, fx, "SFX_MENU_CONFIRM_2", sp_top);
            open_pv_subscreen(mem, fx, is_igm, sp_top);
        }
        return 1;
    }

    if (target == STUB_PV_BACK_BTN) {
        uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
        int is_igm = 0;
        uint32_t fx = find_video_fx(mem, sp_top, &is_igm);
        if (fx) {
            play_flash_sfx(mem, fx, "SFX_MENU_BACK", sp_top);
            close_pv_subscreen(mem, fx, is_igm, sp_top);
        }
        return 1;
    }

    if (target >= STUB_PV_BTN_BASE && target < STUB_PV_BTN_END) {
        unsigned idx = (target - STUB_PV_BTN_BASE) / 4u;
        uint32_t sp_top = ((c->sp & ~7u) - 0x400u);
        int is_igm = 0;
        uint32_t fx = find_video_fx(mem, sp_top, &is_igm);
        if (fx) {
            play_flash_sfx(mem, fx, idx == 7u ? "SFX_MENU_CONFIRM_2" : "SFX_MENU_OPTION_BROWSE_1", sp_top);
        }
        switch (idx) {
        case 0:
            video_cycle_res_preset();
            g_vid_restart_note = 1;
            break;
        case 1: {
            int want_fs = !video_get_fullscreen();
            video_set_fullscreen(want_fs);
            platform_set_fullscreen(want_fs);
            video_save();
            break;
        }
        case 2:
            video_cycle_quality();
            video_apply_device_config(mem);
            break;
        case 3:
            video_cycle_draw_dist();
            video_apply_device_config(mem);
            break;
        case 4:
            video_cycle_msaa();
            g_vid_restart_note = 1;
            break;
        case 5:
            video_cycle_aniso();
            break;
        case 6:
            video_set_mesh_shadow(!video_get_mesh_shadow());
            video_apply_device_config(mem);
            break;
        default:
            video_reset_defaults();
            video_save();
            platform_set_fullscreen(video_get_fullscreen());
            video_apply_device_config(mem);
            g_vid_restart_note = 1;
            break;
        }
        if (fx && g_pv_subscreen) update_pv_subscreen_labels(mem, fx, is_igm, sp_top);
        return 1;
    }

    if (target == FN_SWFMGR_UPDATE) {
        call_original_target(c, mem, target);
        tick_pc_controls_ui(c, mem);
        tick_pc_video_ui(c, mem);
        return 1;
    }

    if (target == FN_GP_OPT_INIT || target == FN_GP_OPT_SETDATA ||
        target == FN_GP_OPT_FROM_FLASH || target == FN_CUST_CTRL_EV) {
        call_original_target(c, mem, target);
        g_ctrl_frames = 0;
        g_vid_frames = 0;
        return 1;
    }

    if (target == FN_CAR_INIT_SETTINGS) {
        uint32_t settings = c->r0;
        call_original_target(c, mem, target);
        if (ok_ptr(settings, 0x24u)) {
            mem[settings + 0x20u] = controls_get_auto_accel() ? 1u : 0u;
        }
        return 1;
    }

    if (target == FN_DEV_SETUP_GAME) {
        g_last_mem = mem;
        call_original_target(c, mem, target);
        video_apply_device_config(mem);
        return 1;
    }

    if (target == FN_TRK_GET_FAR_CLIP) {
        call_original_target(c, mem, target);
        float cur = 0.0f;
        memcpy(&cur, &c->r0, 4u);
        float want = video_get_far_clip();
        if (cur < want) {
            memcpy(&c->r0, &want, 4u);
        }
        return 1;
    }

    if (target == FN_DRV_SET_FOG_START_END) {
        if (video_get_draw_dist() > 0 && c->r2 && ok_ptr(c->r2, 8u)) {
            float s = 0.0f, e = 0.0f;
            memcpy(&s, mem + c->r2, 4u);
            memcpy(&e, mem + c->r2 + 4u, 4u);
            float ws = video_get_fog_start();
            float we = video_get_far_clip();
            if (s < ws) { s = ws; memcpy(mem + c->r2, &s, 4u); }
            if (e < we) { e = we; memcpy(mem + c->r2 + 4u, &e, 4u); }
        }
        call_original_target(c, mem, target);
        return 1;
    }

    if (target == FN_POSTFX_CTOR) {
        g_in_postfx_ctor++;
        call_original_target(c, mem, target);
        g_in_postfx_ctor--;
        return 1;
    }

    if (target == FN_DIM2D_INT_CTOR) {
        if (g_in_postfx_ctor > 0 && c->r1 && c->r2 && ok_ptr(c->r1, 4u) && ok_ptr(c->r2, 4u)) {
            int w = (int)ld4(mem, c->r1);
            int h = (int)ld4(mem, c->r2);
            if (w == 512 && h == 512) {
                int rw = next_pow2_int(resolution_width());
                int rh = next_pow2_int(resolution_height());
                if (rw > 4096) rw = 4096;
                if (rh > 4096) rh = 4096;
                if (rw < 512) rw = 512;
                if (rh < 512) rh = 512;
                st4(mem, c->r1, (uint32_t)rw);
                st4(mem, c->r2, (uint32_t)rh);
            }
        }
        call_original_target(c, mem, target);
        return 1;
    }

    if (target == 0x6cfa90u) {
        g_in_postfx_predraw++;
        call_original_target(c, mem, target);
        g_in_postfx_predraw--;
        return 1;
    }

    if (target == 0x682328u) {
        /* ColoredSceneNode::render overrides material DiffuseColor temporarily and restores
         * it on exit; flush the Glitch dynamic batcher before returning so small nodes such
         * as car ShadowPlanes do not lose their tint/draw state in a later batch. */
        int prev = g_in_colored_render;
        g_in_colored_render = 1;
        call_original_target(c, mem, target);
        g_in_colored_render = prev;
        return 1;
    }

    if (target == 0xa0f774u) {
        if (g_in_colored_render) {
            uint32_t vd = c->r0;
            call_original_target(c, mem, target);
            Cpu fs = *c;
            fs.r0 = vd;
            fs.lr = 0xDEADBEE0u;
            call_original_target(&fs, mem, 0xa0eb14u);
            return 1;
        }
        return 0;
    }

    if (target == FN_RFX_PRINTF) {
        if (getenv("ASPHALT6_TRACE_SWF")) {
            const char *fmt = (c->r0 && guest_ok(c->r0, 1u)) ? (const char *)(mem + c->r0) : "";
            uint32_t args[8];
            args[0] = c->r1; args[1] = c->r2; args[2] = c->r3;
            for (int k = 3; k < 8; k++) {
                args[k] = guest_ok(c->sp + (uint32_t)(k - 3) * 4u, 4u) ? ld4(mem, c->sp + (uint32_t)(k - 3) * 4u) : 0u;
            }
            int ai = 0;
            for (const char *p = fmt; *p; p++) {
                if (*p == '%' && p[1]) {
                    p++;
                    if (*p == '%') { fputc('%', stderr); continue; }
                    while (*p == '-' || *p == '+' || *p == '0' || (*p >= '1' && *p <= '9') || *p == '.') p++;
                    uint32_t v = (ai < 8) ? args[ai++] : 0u;
                    if (*p == 's') fputs((v && guest_ok(v, 1u)) ? (const char *)(mem + v) : "(null)", stderr);
                    else if (*p == 'd' || *p == 'i') fprintf(stderr, "%d", (int32_t)v);
                    else if (*p == 'u') fprintf(stderr, "%u", v);
                    else if (*p == 'x' || *p == 'p') fprintf(stderr, "0x%x", v);
                    else fputc(*p, stderr);
                } else {
                    fputc(*p, stderr);
                }
            }
        }
        return 1;
    }

    if (target == FN_IS_LOWRES_PLAT || target == FN_IS_LOWRES_SCREEN || target == FN_IS_USING_LOWRES_TX) {
        c->r0 = 0u;
        return 1;
    }
    if (target == FN_CALC_OVERLAY) {
        uint32_t in_px = c->r1;
        uint32_t mask_px = c->r2;
        /* Input pixels from CarTga TGAs are BGRA (B=0..7, G=8..15, R=16..23, A=24..31),
         * while glTexImage2D(GL_RGBA) consumes RGBA (R=0..7, G=8..15, B=16..23, A=24..31). */
        uint32_t in_rgba = (in_px & 0xff00ff00u) | ((in_px & 0xffu) << 16) | ((in_px >> 16) & 0xffu);
        if (mask_px == 0xff000000u) {
            c->r0 = in_rgba;
            return 1;
        }
        const uint8_t *b = (c->r3 && guest_ok(c->r3, 12u)) ? (mem + c->r3) : NULL;
        if (!b) { c->r0 = in_rgba; return 1; }
        int m3 = 255 - (int)(mask_px >> 24);
        int m2 = (int)((mask_px >> 16) & 0xffu);
        int m1 = (int)((mask_px >> 8) & 0xffu);
        int m0 = (int)(mask_px & 0xffu);
        int mmax = m3;
        if (m2 > mmax) mmax = m2;
        if (m1 > mmax) mmax = m1;
        if (m0 > mmax) mmax = m0;
        int tr = 0, tg = 0, tb = 0;
        float strength = 0.0f;
        if (m3 == mmax) { tr = b[9]; tg = b[10]; tb = b[11]; strength = (float)m3 / 255.0f; }
        else if (m0 == mmax) { tr = b[6]; tg = b[7]; tb = b[8]; strength = (float)m0 / 255.0f; }
        else if (m1 == mmax) { tr = b[0]; tg = b[1]; tb = b[2]; strength = (float)m1 / 255.0f; }
        else if (m2 == mmax) { tr = b[3]; tg = b[4]; tb = b[5]; strength = (float)m2 / 255.0f; }
        if (strength > 1.0f) strength = 1.0f;
        int in_a = (int)(in_px >> 24);
        int in_r = (int)((in_px >> 16) & 0xffu);
        int in_g = (int)((in_px >> 8) & 0xffu);
        int in_b = (int)(in_px & 0xffu);
        int fr = (int)((float)tr * strength - (float)(128 - in_r));
        int fg = (int)((float)tg * strength - (float)(128 - in_g));
        int fb = (int)((float)tb * strength - (float)(128 - in_b));
        if (fr < 0) fr = 0; else if (fr > 255) fr = 255;
        if (fg < 0) fg = 0; else if (fg > 255) fg = 255;
        if (fb < 0) fb = 0; else if (fb > 255) fb = 255;
        Cpu s = *c;
        s.lr = 0xDEADBEE0u;
        call_target(&s, mem, 0x438fd4u);
        if (s.r0 != 0) {
            fr = (fr * in_a) / 255;
            fg = (fg * in_a) / 255;
            fb = (fb * in_a) / 255;
        }
        /* Output GL_RGBA little-endian: R in bits 0..7, G in bits 8..15, B in bits 16..23, A in bits 24..31 */
        c->r0 = (uint32_t)fr | ((uint32_t)fg << 8) | ((uint32_t)fb << 16) | ((uint32_t)in_a << 24);
        return 1;
    }
    if (target == FN_PRINTER_LOG1) {
        const char *msg = (c->r0 && c->r0 < guest_mem_size) ? (const char *)(mem + c->r0) : "";
        fprintf(stderr, "[glitch:%u] %s\n", c->r1, msg);
        return 1;
    }
    if (target == FN_PRINTER_LOG) {
        const char *tag = (c->r0 && c->r0 < guest_mem_size) ? (const char *)(mem + c->r0) : "";
        const char *msg = (c->r1 && c->r1 < guest_mem_size) ? (const char *)(mem + c->r1) : "";
        fprintf(stderr, "[glitch:%u] %s: %s\n", c->r2, tag, msg);
        return 1;
    }
    if (target == FN_INIT_LICENSE || target == FN_VALIDATE_LICENSE) {
        c->r0 = 1u;
        return 1;
    }
    if (target == FN_GET_IMEI) {
        static const char imei[] = "000000000000000";
        uint32_t dst = c->r1 ? c->r1 : 0x1219600u;
        if (guest_ok(dst, sizeof(imei))) memcpy(mem + dst, imei, sizeof(imei));
        c->r0 = dst;
        return 1;
    }
    if (target == FN_VOX_INIT_AT || target == FN_VOX_INIT_OSL) {
        uint32_t drv = c->r0;
        if (!drv || drv + 0x70u >= guest_mem_size) return 0;
        Cpu s = *c;
        s.r0 = 44100u;
        s.lr = 0xDEADBEE0u;
        call_target(&s, mem, FN_VOX_SET_RATE);

        st4(mem, drv + 0x54u, 1u);
        st4(mem, drv + 0x58u, 1024u);
        st4(mem, drv + 0x5cu, 1024u);
        mem[drv + 0x60u] = 0;
        mem[drv + 0x08u] = 1;
#ifdef _WIN32
        audio_start(mem, drv);
#endif
        c->r0 = 1u;
        return 1;
    }
    return 0;
}
