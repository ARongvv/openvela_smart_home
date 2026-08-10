#!/usr/bin/env python3
"""将项目 README 转为可交付的中文技术 PDF。

依赖系统已提供的 reportlab；不依赖 Pandoc、LibreOffice 或网络下载。
"""

from __future__ import annotations

import html
import re
from datetime import date
from pathlib import Path

from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.cidfonts import UnicodeCIDFont
from reportlab.platypus import (
    BaseDocTemplate,
    Frame,
    KeepTogether,
    PageBreak,
    PageTemplate,
    Paragraph,
    Preformatted,
    Spacer,
    Table,
    TableStyle,
)


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "README.md"
OUTPUT = ROOT / "docs" / "SmartHome_AI_Agent_技术文档.pdf"
FONT_NAME = "STSong-Light"
PAGE_WIDTH, PAGE_HEIGHT = A4
CONTENT_WIDTH = PAGE_WIDTH - 36 * mm


def inline(text: str) -> str:
    """转义 Markdown 文本，并保留最常见的强调和链接可读性。"""

    text = html.escape(text.strip())
    text = re.sub(r"`([^`]+)`", r'<font name="Courier">\1</font>', text)
    text = re.sub(r"\*\*([^*]+)\*\*", r"<b>\1</b>", text)
    text = re.sub(r"\[([^\]]+)\]\([^\)]+\)", r"\1", text)
    return text


def footer(canvas, doc) -> None:
    canvas.saveState()
    canvas.setStrokeColor(colors.HexColor("#D7DFEA"))
    canvas.line(18 * mm, 14 * mm, PAGE_WIDTH - 18 * mm, 14 * mm)
    canvas.setFont(FONT_NAME, 8)
    canvas.setFillColor(colors.HexColor("#5F6B7A"))
    canvas.drawString(18 * mm, 8.5 * mm, "SmartHome AI Agent 技术文档")
    canvas.drawRightString(PAGE_WIDTH - 18 * mm, 8.5 * mm, f"第 {doc.page} 页")
    canvas.restoreState()


def make_styles() -> dict[str, ParagraphStyle]:
    base = getSampleStyleSheet()
    return {
        "title": ParagraphStyle(
            "CnTitle", parent=base["Title"], fontName=FONT_NAME,
            fontSize=24, leading=34, alignment=TA_CENTER,
            textColor=colors.HexColor("#163A63"), spaceAfter=14 * mm,
        ),
        "subtitle": ParagraphStyle(
            "CnSubtitle", parent=base["Normal"], fontName=FONT_NAME,
            fontSize=11, leading=18, alignment=TA_CENTER,
            textColor=colors.HexColor("#526477"), spaceAfter=8 * mm,
        ),
        "h1": ParagraphStyle(
            "CnH1", parent=base["Heading1"], fontName=FONT_NAME,
            fontSize=17, leading=25, textColor=colors.HexColor("#163A63"),
            spaceBefore=10 * mm, spaceAfter=4 * mm, keepWithNext=True,
        ),
        "h2": ParagraphStyle(
            "CnH2", parent=base["Heading2"], fontName=FONT_NAME,
            fontSize=14, leading=21, textColor=colors.HexColor("#235B92"),
            spaceBefore=7 * mm, spaceAfter=3 * mm, keepWithNext=True,
        ),
        "h3": ParagraphStyle(
            "CnH3", parent=base["Heading3"], fontName=FONT_NAME,
            fontSize=12, leading=18, textColor=colors.HexColor("#2E6FAE"),
            spaceBefore=5 * mm, spaceAfter=2 * mm, keepWithNext=True,
        ),
        "body": ParagraphStyle(
            "CnBody", parent=base["BodyText"], fontName=FONT_NAME,
            fontSize=9.5, leading=16, spaceAfter=2.5 * mm,
        ),
        "bullet": ParagraphStyle(
            "CnBullet", parent=base["BodyText"], fontName=FONT_NAME,
            fontSize=9.5, leading=15, leftIndent=6 * mm, firstLineIndent=-4 * mm,
            spaceAfter=1.5 * mm,
        ),
        "code": ParagraphStyle(
            "CnCode", parent=base["Code"], fontName=FONT_NAME,
            fontSize=7.2, leading=9.5, leftIndent=3 * mm, rightIndent=3 * mm,
            backColor=colors.HexColor("#F2F5F8"), borderColor=colors.HexColor("#D7DFEA"),
            borderWidth=0.4, borderPadding=4,
        ),
        "table": ParagraphStyle(
            "CnTable", parent=base["BodyText"], fontName=FONT_NAME,
            fontSize=7.4, leading=10,
        ),
        "table_head": ParagraphStyle(
            "CnTableHead", parent=base["BodyText"], fontName=FONT_NAME,
            fontSize=7.4, leading=10, textColor=colors.white,
        ),
    }


def make_table(lines: list[str], styles: dict[str, ParagraphStyle]):
    rows = []
    for index, line in enumerate(lines):
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        if index == 1 and all(re.fullmatch(r":?-{3,}:?", cell) for cell in cells):
            continue
        style = styles["table_head"] if not rows else styles["table"]
        rows.append([Paragraph(inline(cell), style) for cell in cells])

    if not rows:
        return None
    column_count = len(rows[0])
    width = CONTENT_WIDTH / column_count
    table = Table(rows, colWidths=[width] * column_count, repeatRows=1, hAlign="LEFT")
    table.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#2E6FAE")),
        ("TEXTCOLOR", (0, 0), (-1, 0), colors.white),
        ("GRID", (0, 0), (-1, -1), 0.35, colors.HexColor("#C9D5E3")),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LEFTPADDING", (0, 0), (-1, -1), 4),
        ("RIGHTPADDING", (0, 0), (-1, -1), 4),
        ("TOPPADDING", (0, 0), (-1, -1), 4),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
        ("ROWBACKGROUNDS", (0, 1), (-1, -1), [colors.white, colors.HexColor("#F6F9FC")]),
    ]))
    return table


def markdown_story(markdown: str, styles: dict[str, ParagraphStyle]):
    story = []
    lines = markdown.splitlines()
    index = 0
    while index < len(lines):
        line = lines[index]
        if line.startswith("<p ") or line.startswith("  <img") or line.startswith("</p>"):
            index += 1
            continue
        if line.startswith("```"):
            code = []
            index += 1
            while index < len(lines) and not lines[index].startswith("```"):
                code.append(lines[index])
                index += 1
            story.append(KeepTogether([
                Preformatted("\n".join(code), styles["code"]),
                Spacer(1, 3 * mm),
            ]))
            index += 1
            continue
        if line.startswith("|") and line.rstrip().endswith("|"):
            table_lines = []
            while index < len(lines) and lines[index].startswith("|") and lines[index].rstrip().endswith("|"):
                table_lines.append(lines[index])
                index += 1
            table = make_table(table_lines, styles)
            if table:
                story.extend([table, Spacer(1, 4 * mm)])
            continue
        heading = re.match(r"^(#{1,3})\s+(.+)$", line)
        if heading:
            level = len(heading.group(1))
            heading_flowable = Paragraph(inline(heading.group(2)), styles[f"h{level}"])
            next_index = index + 1
            while next_index < len(lines) and not lines[next_index].strip():
                next_index += 1
            if next_index < len(lines) and lines[next_index].startswith("```"):
                code = []
                next_index += 1
                while next_index < len(lines) and not lines[next_index].startswith("```"):
                    code.append(lines[next_index])
                    next_index += 1
                story.append(KeepTogether([
                    heading_flowable,
                    Spacer(1, 1.5 * mm),
                    Preformatted("\n".join(code), styles["code"]),
                    Spacer(1, 3 * mm),
                ]))
                index = next_index + 1
                continue
            story.append(heading_flowable)
            index += 1
            continue
        if line.strip() in {"---", "***"}:
            story.append(Spacer(1, 2 * mm))
            index += 1
            continue
        bullet = re.match(r"^[-*]\s+(.+)$", line)
        if bullet:
            story.append(Paragraph("• " + inline(bullet.group(1)), styles["bullet"]))
            index += 1
            continue
        if line.strip():
            story.append(Paragraph(inline(line), styles["body"]))
        else:
            story.append(Spacer(1, 1.5 * mm))
        index += 1
    return story


def build() -> None:
    pdfmetrics.registerFont(UnicodeCIDFont(FONT_NAME))
    styles = make_styles()
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    doc = BaseDocTemplate(
        str(OUTPUT), pagesize=A4,
        leftMargin=18 * mm, rightMargin=18 * mm,
        topMargin=20 * mm, bottomMargin=20 * mm,
        title="SmartHome AI Agent 技术文档",
        author="openvela_smarthome",
    )
    frame = Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="main")
    doc.addPageTemplates([PageTemplate(id="main", frames=[frame], onPage=footer)])

    story = [
        Spacer(1, 38 * mm),
        Paragraph("SmartHome AI Agent", styles["title"]),
        Paragraph("面向 OpenVela 的端侧智能家居智能体技术文档", styles["subtitle"]),
        Spacer(1, 14 * mm),
        Paragraph("版本：基于项目主 README 生成", styles["subtitle"]),
        Paragraph(f"生成日期：{date.today().isoformat()}", styles["subtitle"]),
        Spacer(1, 35 * mm),
        Paragraph("内容覆盖：算法与模型设计、远程工具协作、性能与资源分析、代码规范、应用落地、优化迭代与创新点。", styles["subtitle"]),
        PageBreak(),
    ]
    story.extend(markdown_story(SOURCE.read_text(encoding="utf-8"), styles))
    doc.build(story)
    print(OUTPUT)


if __name__ == "__main__":
    build()
