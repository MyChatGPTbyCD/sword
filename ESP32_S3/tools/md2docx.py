#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
md2docx.py —— 把技术文稿的 Markdown 母本导出成 Word。

用法：
    python tools/md2docx.py docs/XXX.md docs/XXX.docx

为什么要这个脚本：
    技术文稿会每天更新。母本用 Markdown（好改、能 diff、AI 好维护），
    对外交付用 docx（能直接在 Word 里看/打印/发给别人）。
    两条命令就能同步，不用手改两份。

支持的 Markdown 子集（够用就行，不追求完整）：
    # ## ### ####   标题
    **粗体**  *斜体*  `行内代码`
    - 项目符号   1. 编号
    > 引用（渲染成带左边框的段落）
    | a | b |   表格（第二行是 |---|---| 分隔）
    ```代码块```
    --- 分隔线
"""
import re
import sys

from docx import Document
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Pt, RGBColor, Cm

CJK_FONT = "微软雅黑"
MONO_FONT = "Consolas"
ACCENT = RGBColor(0x0F, 0x76, 0x6E)
MUTED = RGBColor(0x6B, 0x72, 0x80)


# ---------------------------------------------------------------- 字体工具

def set_run_font(run, name, size=None, bold=None, color=None, mono=False):
    """设置字体。中文必须同时给 w:eastAsia，只设 font.name 不生效。"""
    run.font.name = name
    rPr = run._element.get_or_add_rPr()
    rFonts = rPr.find(qn("w:rFonts"))
    if rFonts is None:
        rFonts = OxmlElement("w:rFonts")
        rPr.append(rFonts)
    rFonts.set(qn("w:ascii"), name)
    rFonts.set(qn("w:hAnsi"), name)
    rFonts.set(qn("w:eastAsia"), name)
    if size is not None:
        run.font.size = Pt(size)
    if bold is not None:
        run.font.bold = bold
    if color is not None:
        run.font.color.rgb = color
    if mono:
        run.font.name = name


def style_document(doc):
    """全局样式：正文、标题、代码。"""
    normal = doc.styles["Normal"]
    normal.font.name = CJK_FONT
    normal.font.size = Pt(10.5)
    normal.element.rPr.rFonts.set(qn("w:eastAsia"), CJK_FONT)

    for lvl, (size, color) in enumerate(
        [(20, RGBColor(0x11, 0x18, 0x27)),
         (16, ACCENT),
         (13, RGBColor(0x1C, 0x20, 0x28)),
         (11.5, RGBColor(0x37, 0x41, 0x51))], start=1):
        st = doc.styles[f"Heading {lvl}"]
        st.font.name = CJK_FONT
        st.font.size = Pt(size)
        st.font.bold = True
        st.font.color.rgb = color
        st.element.rPr.rFonts.set(qn("w:eastAsia"), CJK_FONT)

    for section in doc.sections:
        section.top_margin = Cm(2.2)
        section.bottom_margin = Cm(2.2)
        section.left_margin = Cm(2.4)
        section.right_margin = Cm(2.0)


# ---------------------------------------------------------------- 行内解析

INLINE = re.compile(r"(\*\*.+?\*\*|`[^`]+`|\*[^*]+\*)")


def add_inline(par, text, size=10.5, base_bold=False):
    """把 **粗体** / `代码` / *斜体* 拆成多个 run。"""
    for part in INLINE.split(text):
        if not part:
            continue
        if part.startswith("**") and part.endswith("**") and len(part) > 4:
            r = par.add_run(part[2:-2])
            set_run_font(r, CJK_FONT, size, bold=True)
        elif part.startswith("`") and part.endswith("`") and len(part) > 2:
            r = par.add_run(part[1:-1])
            set_run_font(r, MONO_FONT, size - 1.0, bold=base_bold,
                         color=RGBColor(0xB9, 0x1C, 0x1C))
        elif part.startswith("*") and part.endswith("*") and len(part) > 2:
            r = par.add_run(part[1:-1])
            set_run_font(r, CJK_FONT, size, bold=base_bold)
            r.font.italic = True
        else:
            r = par.add_run(part)
            set_run_font(r, CJK_FONT, size, bold=base_bold)


def shade(cell, hex_color):
    tcPr = cell._tc.get_or_add_tcPr()
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:fill"), hex_color)
    tcPr.append(shd)


def add_quote(doc, text):
    p = doc.add_paragraph()
    p.paragraph_format.left_indent = Cm(0.5)
    p.paragraph_format.space_before = Pt(4)
    p.paragraph_format.space_after = Pt(4)
    pPr = p._p.get_or_add_pPr()
    borders = OxmlElement("w:pBdr")
    left = OxmlElement("w:left")
    left.set(qn("w:val"), "single")
    left.set(qn("w:sz"), "18")
    left.set(qn("w:space"), "8")
    left.set(qn("w:color"), "0F766E")
    borders.append(left)
    pPr.append(borders)
    add_inline(p, text, size=10)


def add_code_block(doc, lines):
    for line in lines:
        p = doc.add_paragraph()
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(0)
        p.paragraph_format.left_indent = Cm(0.4)
        p.paragraph_format.line_spacing = 1.0
        r = p.add_run(line if line else " ")
        set_run_font(r, MONO_FONT, 8.8, color=RGBColor(0x1F, 0x29, 0x37))
        pPr = p._p.get_or_add_pPr()
        shd = OxmlElement("w:shd")
        shd.set(qn("w:val"), "clear")
        shd.set(qn("w:fill"), "F3F4F6")
        pPr.append(shd)
    doc.add_paragraph().paragraph_format.space_after = Pt(2)


def add_table(doc, rows):
    cols = len(rows[0])
    t = doc.add_table(rows=0, cols=cols)
    t.style = "Table Grid"
    t.alignment = WD_TABLE_ALIGNMENT.LEFT

    for i, row in enumerate(rows):
        cells = t.add_row().cells
        for j in range(cols):
            txt = row[j] if j < len(row) else ""
            cell = cells[j]
            cell.text = ""
            p = cell.paragraphs[0]
            p.paragraph_format.space_before = Pt(1)
            p.paragraph_format.space_after = Pt(1)
            add_inline(p, txt, size=9.2, base_bold=(i == 0))
            if i == 0:
                shade(cell, "E8F1EF")
    doc.add_paragraph().paragraph_format.space_after = Pt(2)


# ---------------------------------------------------------------- 主流程

def convert(md_path, docx_path):
    with open(md_path, encoding="utf-8") as f:
        lines = f.read().split("\n")

    doc = Document()
    style_document(doc)

    i = 0
    n = len(lines)
    in_code = False
    code_buf = []
    table_buf = []

    def flush_table():
        nonlocal table_buf
        if len(table_buf) >= 2:
            add_table(doc, table_buf)
        table_buf = []

    while i < n:
        line = lines[i]
        stripped = line.strip()

        # ---- 代码块 ----
        if stripped.startswith("```"):
            if in_code:
                add_code_block(doc, code_buf)
                code_buf = []
                in_code = False
            else:
                in_code = True
            i += 1
            continue
        if in_code:
            code_buf.append(line.rstrip())
            i += 1
            continue

        # ---- 表格 ----
        if stripped.startswith("|") and stripped.endswith("|"):
            cells = [c.strip() for c in stripped.strip("|").split("|")]
            if all(re.fullmatch(r":?-{2,}:?", c) for c in cells if c):
                i += 1
                continue          # 分隔行，跳过
            table_buf.append(cells)
            i += 1
            continue
        else:
            flush_table()

        # ---- 空行 ----
        if not stripped:
            i += 1
            continue

        # ---- 分隔线 ----
        if re.fullmatch(r"-{3,}|\*{3,}", stripped):
            p = doc.add_paragraph()
            pPr = p._p.get_or_add_pPr()
            bdr = OxmlElement("w:pBdr")
            bottom = OxmlElement("w:bottom")
            bottom.set(qn("w:val"), "single")
            bottom.set(qn("w:sz"), "6")
            bottom.set(qn("w:space"), "1")
            bottom.set(qn("w:color"), "D1D5DB")
            bdr.append(bottom)
            pPr.append(bdr)
            i += 1
            continue

        # ---- 标题 ----
        m = re.match(r"^(#{1,4})\s+(.*)$", stripped)
        if m:
            level = len(m.group(1))
            text = m.group(2)
            if level == 1:
                p = doc.add_heading(level=0)
                add_inline(p, text, size=22)
            else:
                p = doc.add_heading(level=level - 1)
                add_inline(p, text, size={1: 20, 2: 16, 3: 13, 4: 11.5}[level])
            i += 1
            continue

        # ---- 引用 ----
        if stripped.startswith(">"):
            add_quote(doc, stripped.lstrip("> ").strip())
            i += 1
            continue

        # ---- 无序列表 ----
        m = re.match(r"^[-*+]\s+(.*)$", stripped)
        if m:
            p = doc.add_paragraph(style="List Bullet")
            p.paragraph_format.space_before = Pt(1)
            p.paragraph_format.space_after = Pt(1)
            add_inline(p, m.group(1))
            i += 1
            continue

        # ---- 有序列表 ----
        m = re.match(r"^\d+[.)]\s+(.*)$", stripped)
        if m:
            p = doc.add_paragraph(style="List Number")
            p.paragraph_format.space_before = Pt(1)
            p.paragraph_format.space_after = Pt(1)
            add_inline(p, m.group(1))
            i += 1
            continue

        # ---- 普通段落 ----
        p = doc.add_paragraph()
        p.paragraph_format.space_after = Pt(5)
        p.paragraph_format.line_spacing = 1.35
        add_inline(p, stripped)
        i += 1

    flush_table()
    if code_buf:
        add_code_block(doc, code_buf)

    doc.save(docx_path)
    print(f"已生成 {docx_path}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("用法: python md2docx.py <in.md> <out.docx>")
    convert(sys.argv[1], sys.argv[2])
