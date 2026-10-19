#!/usr/bin/env python3
"""把 pptx 转成 markdown：保留标题层级、正文缩进、表格、图片、备注。"""
import hashlib
import os
import re
import sys

from pptx import Presentation
from pptx.enum.shapes import MSO_SHAPE_TYPE

SRC = sys.argv[1]
OUT_MD = sys.argv[2]
IMG_DIR_NAME = sys.argv[3]

prs = Presentation(SRC)
SLIDE_W, SLIDE_H = prs.slide_width, prs.slide_height
base_dir = os.path.dirname(os.path.abspath(OUT_MD))
img_dir = os.path.join(base_dir, IMG_DIR_NAME)
os.makedirs(img_dir, exist_ok=True)

seen_hash = {}


def clean(text):
    if text is None:
        return ""
    text = text.replace("\x0b", "\n").replace("\r", "\n")
    return text.strip()


def iter_shapes(shapes):
    """递归展开组合，按阅读顺序（上→下、左→右）返回叶子形状。"""
    out = []
    for sh in shapes:
        if sh.shape_type == MSO_SHAPE_TYPE.GROUP:
            out.extend(iter_shapes(sh.shapes))
        else:
            out.append(sh)
    return out


def sort_key(sh):
    top = sh.top if sh.top is not None else 0
    left = sh.left if sh.left is not None else 0
    # 同一行（垂直位置接近）按 left 排
    return (round(top / 200000), left)


def save_picture(sh, slide_no, idx):
    try:
        blob = sh.image.blob
        ext = sh.image.ext
    except Exception:
        return None
    digest = hashlib.sha1(blob).hexdigest()[:12]
    if digest in seen_hash:
        return seen_hash[digest]
    fname = f"s{slide_no:03d}_{idx}.{ext}"
    with open(os.path.join(img_dir, fname), "wb") as f:
        f.write(blob)
    seen_hash[digest] = fname
    return fname


def para_lines(tf):
    """把文本框段落转成 (level, text) 列表。"""
    res = []
    for p in tf.paragraphs:
        txt = clean(p.text)
        if not txt:
            continue
        res.append((p.level or 0, txt.replace("\n", " ")))
    return res


def table_md(sh):
    tbl = sh.table
    rows = []
    for r in tbl.rows:
        cells = []
        for c in r.cells:
            t = clean(c.text).replace("\n", "<br>").replace("|", "\\|")
            cells.append(t)
        rows.append(cells)
    if not rows:
        return ""
    width = max(len(r) for r in rows)
    rows = [r + [""] * (width - len(r)) for r in rows]
    lines = ["| " + " | ".join(rows[0]) + " |",
             "| " + " | ".join(["---"] * width) + " |"]
    for r in rows[1:]:
        lines.append("| " + " | ".join(r) + " |")
    return "\n".join(lines)


def title_text(sh):
    if not sh.has_text_frame:
        return ""
    txt = clean(sh.text_frame.text)
    return txt.replace("\n", " ")


md = []
slide_titles = []

for i in range(len(prs.slides)):
    slide = prs.slides[i]
    no = i + 1
    shapes = sorted(iter_shapes(slide.shapes), key=sort_key)

    # --- 识别本页标题 ---
    title_shape = None
    for sh in shapes:
        if sh.is_placeholder and sh.placeholder_format.type in (1, 3, 13):  # TITLE/CENTER_TITLE
            if title_text(sh):
                title_shape = sh
                break
    if title_shape is None:
        # 取页面上部、文本较短、字号较大的形状作为标题
        cands = []
        for sh in shapes:
            if not sh.has_text_frame:
                continue
            txt = title_text(sh)
            if not txt:
                continue
            top = sh.top or 0
            if top > SLIDE_H * 0.30:
                continue
            size = 0
            for p in sh.text_frame.paragraphs:
                for r in p.runs:
                    if r.font.size:
                        size = max(size, r.font.size.pt)
            cands.append((size, -top, sh, txt))
        if cands:
            cands.sort(key=lambda x: (-x[0], -x[1]))
            title_shape = cands[0][2]

    title = title_text(title_shape) if title_shape else ""
    body_shapes = [s for s in shapes if s is not title_shape]

    slide_titles.append((no, title))

    md.append(f"\n<!-- slide {no} -->\n")
    if title:
        md.append(f"## {title}\n")
    # 标题框里除了首行以外的内容也当正文
    if title_shape is not None:
        extra = [t for lv, t in para_lines(title_shape.text_frame)][1:]
        for t in extra:
            md.append(t + "\n")

    img_idx = 0
    text_block = []

    def flush_text():
        if text_block:
            md.append("".join(text_block) + "\n")
            text_block.clear()

    for sh in body_shapes:
        # 图片
        if sh.shape_type == MSO_SHAPE_TYPE.PICTURE:
            img_idx += 1
            fname = save_picture(sh, no, img_idx)
            if fname:
                flush_text()
                md.append(f"![P{no}]({IMG_DIR_NAME}/{fname})\n")
            continue

        # 表格
        if getattr(sh, "has_table", False) and sh.has_table:
            t = table_md(sh)
            if t:
                flush_text()
                md.append(t + "\n")
            continue

        # 文本
        if sh.has_text_frame:
            for lv, txt in para_lines(sh.text_frame):
                indent = "  " * min(lv, 4)
                if re.match(r"^([-*+]|\d+[.、)])\s", txt):
                    text_block.append(f"{indent}{txt}\n")
                else:
                    text_block.append(f"{indent}- {txt}\n")
    flush_text()

    # 备注
    if slide.has_notes_slide:
        note = clean(slide.notes_slide.notes_text_frame.text)
        if note:
            md.append(f"> 备注：{note.replace(chr(10), ' ')}\n")

# 组装文档
header = [
    f"# {os.path.splitext(os.path.basename(SRC))[0]}\n",
    f"> 由 PPT 自动转换，共 {len(prs.slides)} 页。图片存放于 `{IMG_DIR_NAME}/`。\n",
    "\n## 目录\n",
]
for no, t in slide_titles:
    if t:
        header.append(f"- P{no} · {t}\n")

with open(OUT_MD, "w", encoding="utf-8") as f:
    f.write("".join(header))
    f.write("\n---\n")
    f.write("".join(md))

print("slides:", len(prs.slides))
print("images:", len(seen_hash))
print("out:", OUT_MD)
