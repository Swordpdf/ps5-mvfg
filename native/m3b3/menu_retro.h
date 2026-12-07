/* menu_retro.h - the original v0.8 neon renderer, kept separate from the Riviera menu so upstream menu changes
 * conflict with fewer files. Included by menu_draw.h after the drawing helpers and the font atlases. */
#pragma once

static void md_render_retro(uint16_t *cv, const md_view &v)
{
    g_mf_atlas = &g_atlas_retro;
    memset(cv, 0, (size_t)MD_W * MD_H * 8u);
    g_md_tg0 = md_retro_col(v.theme, MD_R_TEXT), g_md_tg1 = md_retro_col(v.theme, MD_R_BORDER1);

    const md_rgb rmag = md_retro_col(v.theme, MD_R_BORDER1);
    const md_rgb rvio = md_retro_col(v.theme, MD_R_BORDER2);
    const md_rgb rcy = md_retro_col(v.theme, MD_R_BORDER3);
    const md_rgb rbody0 = md_retro_col(v.theme, MD_R_BODY0), rbody1 = md_retro_col(v.theme, MD_R_BODY1);
    const md_rgb rglow = md_retro_col(v.theme, MD_R_GLOW), rtext = md_retro_col(v.theme, MD_R_TEXT);
    g_md_g0 = rmag, g_md_g1 = rvio, g_md_g2 = rcy;

    /* the panel, in one pass from transparent: outer glow, translucent body, top sheen, gradient border */
    g_md_cw = MD_W, g_md_ch = MD_H;
    const float cx = MD_W / 2.f, cy = MD_LAY_H / 2.f, hw = MD_W / 2.f - MD_INSET, hh = MD_LAY_H / 2.f - MD_INSET;
    const md_rgb BODY0 = rbody0, BODY1 = rbody1;
    for (int y = 0; y < MD_LAY_H; y++)
    {
        const float py = (float)y + 0.5f;
        const md_rgb body = md_mix(BODY0, BODY1, py / MD_LAY_H);
        const float sheen = md_clip01(1.f - (py - MD_INSET) / 220.f) * 0.05f;
        /* well inside the border (d < -3.5: no glow, no stroke) a row is one colour: worked out once */
        uint16_t in[4] = {0, 0, 0, 0};
        md_over(in, body, 0.88f);
        md_over(in, MD_WHITE, sheen);
        uint16_t *c = md_px(cv, 0, y);
        for (int x = 0; x < MD_W; x++, c += 4)
        {
            const float px = (float)x + 0.5f;
            const float d = md_sd_rrect(px, py, cx, cy, hw, hh, MD_RAD);
            if (d < -3.5f)
            {
                memcpy(c, in, 8);
                continue;
            }
            c[0] = c[1] = c[2] = c[3] = 0;
            if (d > 100.f)
                continue;
            const md_rgb gr = md_grad(px, py);
            if (d > 0.f)
                md_over(c, gr, 0.55f * md_exp(-d / 11.f));
            const float inside = md_clip01(0.5f - d);
            if (inside > 0.f)
            {
                md_over(c, body, inside * 0.88f);
                md_over(c, MD_WHITE, inside * sheen);
            }
            md_over(c, gr, md_clip01(1.f - md_abs(d + 1.5f) / 1.5f));
        }
    }

    /* header: title, subtitle, sparkle */
    const float L = MD_L;
    g_md_scale = 1.f;
    md_text(cv, MF_TITLE, L, MD_INSET + 34, "FRAME GEN", rtext, 3.f, MD_TITLE_GRAD);
    g_md_scale = v.theme.head_scale;
    md_text(cv, MF_SUB, L + 2, MD_INSET + 136,
            v.page == 10  ? "BANNER"
            : v.page == 9   ? "MANAGE THEMES"
            : v.page == 8 ? "LAYOUT AND SIZE"
            : v.page == 7 ? "FONT SIZE"
            : v.page == 6 ? "COLOURS"
            : v.page == 5 ? "MENU SETTINGS"
            : v.page == 4 ? "UPSCALING"
            : v.page == 3 ? "YOUR XML PATCHES"
            : v.page == 2 ? "GAME PATCHES"
            : v.page == 1 ? "TUNING"
                          : "PS5-MVFG  ·  " MD_VERSION,
            rmag, 7.f);
    g_md_scale = 1.f;
    const int sx = MD_W - MD_INSET - 150, sy = MD_INSET + 26;
    md_image(cv, g_mf_glow, sx, sy, rmag, 0.9f);
    md_text(cv, MF_SPARK, (float)sx, (float)sy, "✦", md_rgb{255, 120, 230}, 0.f);

    /* status chips: real fps, generated fps, the output format */
    {
        const float y = MD_INSET + 196;
        char s[32];
        float x = L;
        md_dot(cv, x + 8, y + 15, MD_CYAN, 7);
        if (v.real_fps >= 0)
            snprintf(s, sizeof(s), "%d REAL", v.real_fps);
        else
            snprintf(s, sizeof(s), "-- REAL");
        x = md_text(cv, MF_STAT, x + 26, y, s, md_rgb{200, 230, 245}, 2.f) + 44.f;
        md_dot(cv, x + 8, y + 15, rmag, 7);
        if (v.gen_fps >= 0)
            snprintf(s, sizeof(s), "%d GEN", v.gen_fps);
        else
            snprintf(s, sizeof(s), "-- GEN");
        x = md_text(cv, MF_STAT, x + 26, y, s, md_rgb{245, 205, 235}, 2.f) + 56.f;
        md_text(cv, MF_STAT, x, y, v.hdr ? "HDR 10-BIT" : "SDR 8-BIT", md_rgb{150, 158, 190}, 2.f);
    }
    md_hline(cv, MD_INSET + 252, 1.2f, L - 10, MD_W - L + 10, rtext, 0.7f, true);

    /* the rows (seven fit at 90 px a row, six at the mock-up's 98) */
    int count = 0;
    const md_item *items = md_page_items(v.page, &count);
    if (count > MD_MAX_ITEMS)
        count = MD_MAX_ITEMS;
    const float desc_scale = v.theme.desc_scale;
    const float row_h = count > 7 ? 72.f : count > 6 ? 80.f : count > 5 ? 90.f : (float)MD_ROW_H;
    const float base_scale = v.theme.opt_scale;
    /* the Retro panel shows nine rows; longer pages scroll with the selection */
    const int vis = 9;
    int scroll = v.scroll < 0 ? 0 : v.scroll;
    if (scroll > count - vis)
        scroll = count > vis ? count - vis : 0;
    if (v.sel >= 0 && v.sel < scroll)
        scroll = v.sel;
    if (v.sel >= scroll + vis)
        scroll = v.sel - vis + 1;
    if (scroll < 0)
        scroll = 0;
    const int shown = count - scroll < vis ? count - scroll : vis;
    for (int r = 0; r < shown; r++)
    {
        const int i = scroll + r;
        const md_item &it = items[i];
        const float ry = MD_Y0 + (float)r * row_h, rc = ry + row_h / 2.f;
        const bool sel = i == v.sel;
        if (sel) /* a glowing magenta capsule */
        {
            const float chw = MD_W / 2.f - MD_INSET - 22, chh = row_h / 2.f - 8, cr = (row_h - 16) / 2.f;
            md_capsule(cv, MD_W / 2.f, rc, chw, chh, cr, rglow, 0.45f, 8.f, 0.f, 0.f, 1.f);
            md_capsule(cv, MD_W / 2.f, rc, chw, chh, cr, rglow, 0.f, 1.f, 0.16f, 1.f, 1.f);
        }
        else if (r < shown - 1) /* separators */
            md_hline(cv, ry + row_h, 0.8f, L, MD_W - L, rtext, 0.07f, false);
        g_md_scale = base_scale;
        const md_rgb ic = sel ? rglow : (i % 2 == 0 ? md_rgb{120, 200, 255} : md_rgb{200, 140, 255});
        md_text(cv, MF_ICON, L + 4, rc - 30.f * g_md_scale, it.icon, ic, 0.f);
        const int lf = sel ? MF_ROWB : MF_ROW;
        const md_rgb lc = rtext;
        const float rx_end = MD_W - L + 6, lx = L + 82;
        const float avail = rx_end - lx;
        char cut[128];
        if (!it.nvals)
        {
            const bool chev = !it.info && strcmp(it.icon, "←") != 0; /* "Back" and information rows have none */
            const float room = avail - (chev ? 48.f : 0.f);
            const float lw = md_text_w(lf, it.label, 0.f);
            float rs = lw > room && lw > 0.f ? room / lw : 1.f;
            if (rs < 0.66f)
                rs = 0.66f;
            g_md_scale = base_scale * rs;
            md_text(cv, lf, lx, rc - 26.f * g_md_scale,
                    md_fit(lf, it.label, room, cut, sizeof(cut)), lc, 0.f);
            if (chev)
                md_text(cv, MF_CHEV, rx_end - 28, rc - 34.f * g_md_scale, "›", md_rgb{220, 226, 240}, 0.f);
            continue;
        }
        int vi = v.vals[i];
        const bool shown_only = vi == it.nvals && vi < MD_MAX_VALS && it.vals[vi] && it.vals[vi][0];
        if (vi < 0 || (vi >= it.nvals && !shown_only))
            vi = 0;
        const char *s = it.vals[vi] ? it.vals[vi] : "";
        const bool on = !shown_only && strcmp(s, "OFF") != 0 && strcmp(s, "UNAVAILABLE") != 0;
        const md_rgb col = on ? MD_CYAN : md_rgb{138, 144, 168};
        /* fit the label and its pill together: only crowded rows shrink, and only as much as needed */
        const float fixed = 20.f + 70.f + (sel ? 36.f : 0.f);
        const float lw = md_text_w(lf, it.label, 0.f), tw0 = md_text_w(MF_PILL, s, 2.f);
        float rs = 1.f;
        if (lw + tw0 + fixed > avail && lw + tw0 > 0.f)
            rs = (avail - fixed) / (lw + tw0);
        if (rs < 0.66f)
            rs = 0.66f;
        if (rs > 1.f)
            rs = 1.f;
        g_md_scale = base_scale * rs;
        const float tw = md_text_w(MF_PILL, s, 2.f);
        float pw = (float)(int)(tw + 70.f + (sel ? 36.f : 0.f));
        if (pw < 150.f)
            pw = 150.f;
        const float pcx = rx_end - pw / 2.f;
        md_text(cv, lf, lx, rc - 26.f * g_md_scale,
                md_fit(lf, it.label, rx_end - pw - 20.f - lx, cut, sizeof(cut)), lc, 0.f);
        md_capsule(cv, pcx, rc, pw / 2.f, 30.f, 30.f, col, on ? 0.35f : 0.f, 7.f, on ? 0.14f : 0.06f, 1.f, 1.f);
        float tx;
        if (sel) /* the knob */
        {
            md_capsule(cv, pcx, rc, pw / 2.f, 30.f, 30.f, rglow, 0.f, 1.f, 0.22f, 0.f, 1.f);
            md_dot(cv, pcx - pw / 2.f + 30.f, rc, rglow, 13.f);
            tx = pcx - pw / 2.f + 56.f;
        }
        else
            tx = pcx - tw / 2.f;
        md_text(cv, MF_PILL, tx, rc - 19.f * g_md_scale, s, on ? rtext : col, 2.f);
    }
    g_md_scale = 1.f;

    /* help (up to two lines), footer: credit with the X logo, what Circle does */
    {
        const char *h = (v.sel >= 0 && v.sel < count && items[v.sel].help) ? items[v.sel].help : "";
        char hbuf[1024];
        const char *hl[3] = {"", "", ""};
        g_md_scale = desc_scale;
        const int hn = md_wrap_help(h, MF_HELP, (float)(MD_W - 2 * MD_L), hbuf, sizeof(hbuf), hl, 3);
        float y = MD_Y0 + (float)shown * row_h + 26.f;
        for (int line = 0; line < hn; line++, y += 34.f * g_md_scale)
            md_text(cv, MF_HELP, L, y, hl[line], md_rgb{154, 163, 192}, 0.f);
    }
    g_md_scale = 1.f;
    const float yf = MD_LAY_H - MD_INSET - 62;
    const md_rgb FOOT = {125, 132, 163};
    g_md_scale = v.theme.foot_scale;
    const float xl = L + md_text_w(MF_FOOT, "MENU BY", 4.f) + 18.f;
    md_text(cv, MF_FOOT, L, yf, "MENU BY", FOOT, 4.f);
    md_image(cv, g_mf_xlogo, (int)(xl + 0.5f), (int)yf + 3, md_rgb{200, 206, 225}, 1.f);
    md_text(cv, MF_FOOT, xl + MF_XLOGO_BOX + 14, yf, "@SWORD_PDF", md_rgb{190, 196, 220}, 3.f);
    const char *hint = v.page ? "○  BACK" : "○  CLOSE";
    const float hw_ = md_text_w(MF_FOOT, hint, 2.f) + 36.f;
    md_capsule(cv, MD_W - L - hw_ / 2.f + 6.f, yf + 14.f, hw_ / 2.f, 22.f, 22.f, FOOT, 0.f, 1.f, 0.f, 0.8f, 0.8f);
    md_text(cv, MF_FOOT, MD_W - L - hw_ + 24.f, yf, hint, md_rgb{160, 168, 196}, 2.f);
    g_md_scale = 1.f;
}

