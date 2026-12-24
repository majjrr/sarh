"""Private ODF writer. Called with python3 -I inside a fresh SARH build directory."""

import json
import re
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

MIME = "application/vnd.oasis.opendocument.text"
NS = {s: f"urn:oasis:names:tc:opendocument:xmlns:{s}:1.0"
      for s in ("office", "style", "text", "table", "draw", "manifest")}
NS.update(draw="urn:oasis:names:tc:opendocument:xmlns:drawing:1.0",
          fo="urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0",
          svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0",
          xlink="http://www.w3.org/1999/xlink")
for alias, uri in NS.items():
    ET.register_namespace(alias, uri)


def q(key):
    prefix, name = key.split(":")
    return "{" + NS[prefix] + "}" + name


def add(parent, key, attrs=None):
    return ET.SubElement(parent, q(key), {q(k): str(v) for k, v in (attrs or {}).items()})


def write(node, value):
    """ODF collapses repeated spaces and ignores raw line breaks."""
    for token in re.split(r"( {2,}|^ | $|\t|\r?\n|\u2028)", str(value)):
        if not token:
            continue
        if token.startswith(" ") and token.isspace():
            add(node, "text:s", {"text:c": len(token)})
        elif token == "\t":
            add(node, "text:tab")
        elif token in ("\n", "\r\n", "\u2028"):
            add(node, "text:line-break")
        elif len(node):
            node[-1].tail = (node[-1].tail or "") + token
        else:
            node.text = (node.text or "") + token


def template(path, styles):
    """Only import named paragraph formatting. Ignore content, scripts,
    external references, binary data, events and page headers completely."""
    names = {}
    if not path:
        return names
    if not Path(path).is_file() or Path(path).stat().st_size > 128 * 1024 * 1024:
        raise ValueError("Шаблон не найден или его размер превышает 128 МБ.")
    with zipfile.ZipFile(path) as src:
        types = (MIME.encode(), (MIME + "-template").encode())
        if src.getinfo("mimetype").file_size > 256 or src.read("mimetype") not in types:
            raise ValueError("Шаблон должен быть файлом Writer в формате OTT или ODT.")
        with src.open("styles.xml") as part:
            raw = part.read(8 * 1024 * 1024 + 1)
        if len(raw) > 8 * 1024 * 1024 or b"<!DOCTYPE" in raw or b"\0" in raw:
            raise ValueError("Слишком большой или недопустимый styles.xml.")
        tree = ET.fromstring(raw.decode("utf-8-sig"))
    allow = {q("fo:" + key) for key in (
        "margin-left margin-right margin-top margin-bottom text-align text-indent line-height "
        "keep-with-next keep-together orphans widows color background-color font-size font-style "
        "font-weight font-family letter-spacing text-transform font-variant"
    ).split()}
    allow.add(q("style:auto-text-indent"))
    fonts = {f.get(q("style:name")): f.get(q("svg:font-family"))
             for f in tree.findall("office:font-face-decls/style:font-face", NS)}
    # Prefix internal names to prevent collisions with generated styles. Retain
    # original display names in the Writer sidebar.
    for src in tree.findall("office:styles/style:style", NS):
        if src.get(q("style:family")) != "paragraph":
            continue
        name = src.get(q("style:name"), "")
        if not name or len(name) > 256:
            continue
        label = src.get(q("style:display-name"), name)
        attrs = {"style:name": "Tpl_" + name, "style:display-name": label, "style:family": "paragraph"}
        parent = src.get(q("style:parent-style-name"))
        if parent:
            attrs["style:parent-style-name"] = "Tpl_" + parent
        dest = add(styles, "style:style", attrs)
        for key in ("style:paragraph-properties", "style:text-properties"):
            prop = src.find(key, NS)
            if prop is None:
                continue
            child = add(dest, key)
            child.attrib.update({k: v for k, v in prop.attrib.items() if k in allow})
            family = fonts.get(prop.get(q("style:font-name")))
            if family:
                child.set(q("fo:font-family"), family)
        names[name] = names[label] = "Tpl_" + name
    if not names:
        raise ValueError("В шаблоне нет стилей абзаца.")
    return names


class Report:
    def __init__(self, data):
        p = self.p = data["options"]
        self.blocks = data["blocks"]
        self.logo = data.get("logo", {})
        self.map = json.loads(p["officeStyles"].strip() or "{}")
        if not isinstance(self.map, dict) or not all(isinstance(s, str) for s in self.map.values()):
            raise ValueError("Нужен JSON-объект со строковыми именами стилей Writer.")
        self.course = p["coverStyle"] == "project" and p["report"].upper() == "КУРСОВОЙ ПРОЕКТ"
        self.masters = set()
        self.width = 210 - p["leftMm"] - p["rightMm"]
        self.images = []
        self.table_no = 0
        self.styles_doc = ET.Element(q("office:document-styles"), {q("office:version"): "1.3"})
        self.content = ET.Element(q("office:document-content"), {q("office:version"): "1.3"})
        self.styles = add(self.styles_doc, "office:styles")
        self.imported = template(data["template"], self.styles)
        self.auto = add(self.content, "office:automatic-styles")
        self.body = add(add(self.content, "office:body"), "office:text")
        self.layout()
        self.formats()

    def style(self, name, family, parent=None, props=None, text=None, master=None):
        attrs = {"style:name": "SARH_" + name, "style:family": family}
        if parent:
            attrs["style:parent-style-name"] = parent
        if master:
            attrs["style:master-page-name"] = master
        group = self.auto if family in ("graphic", "table", "table-column", "table-cell") else self.styles
        node = add(group, "style:style", attrs)
        if props:
            add(node, "style:" + family + "-properties", props)
        if text:
            add(node, "style:text-properties", text)
        return node

    def layout(self):
        p = self.p
        auto = add(self.styles_doc, "office:automatic-styles")
        masters = add(self.styles_doc, "office:master-styles")
        for name in ("Report", "Cover"):
            page = add(auto, "style:page-layout", {"style:name": name})
            attrs = {"fo:page-width": "210mm", "fo:page-height": "297mm",
                     "style:print-orientation": "portrait", "style:num-format": "1"}
            for side in ("left", "right", "top", "bottom"):
                attrs["fo:margin-" + side] = str(p[side + "Mm"]) + "mm"
            add(page, "style:page-layout-properties", attrs)
            master = add(masters, "style:master-page", {"style:name": name,
                         "style:page-layout-name": name, "style:next-style-name": "Report"})
            if name == "Report" and p["headers"]:
                footer = add(page, "style:footer-style")
                add(footer, "style:header-footer-properties", {"fo:margin-top": "3mm"})
                line = self.para(add(master, "style:footer"), "folio")
                add(line, "text:page-number", {"text:select-page": "current"}).text = "2" if p["cover"] else "1"

    def formats(self):
        p = self.p
        font = {"fo:font-family": p["serif"], "fo:font-size": f"{p['bodySize']}pt"}
        mono = {"fo:font-family": p["mono"], "fo:font-size": f"{p['codeSize']}pt"}
        regular = {"fo:text-indent": "0mm", "fo:line-height": "100%", "fo:margin-top": "0mm",
                   "fo:margin-bottom": "0mm", "fo:text-align": "start"}
        center = {**regular, "fo:text-align": "center"}
        body = {**regular, "fo:text-indent": f"{p['indentMm']}mm", "fo:text-align": "justify",
                "fo:line-height": f"{p['linePercent']}%", "fo:margin-bottom": "1mm"}
        self.style("base", "paragraph", props=regular, text=font)

        def paragraph(key, source, para, style, force=None, force_text=None):
            custom = self.map.get(key, "").strip()
            parent = self.imported.get(custom or source)
            if custom and not parent:
                raise ValueError(f"В шаблоне не найден стиль абзаца «{custom}» ({key}).")
            return self.style(key, "paragraph", parent or "SARH_base", force if parent else para,
                              force_text if parent else style)

        paragraph("body", "Text body", body, font,
                  {"fo:line-height": body["fo:line-height"], "fo:text-indent": body["fo:text-indent"]}, font)
        paragraph("cover", "Основной текст на титульной", center, {"fo:font-size": "14pt"})
        paragraph("title", "Заголовок 1 на титульной", {**center, "fo:line-height": "120%"},
                  {"fo:font-size": "20pt", "fo:font-weight": "bold"})
        paragraph("report", "Заголовок 2 на титульной", center, {"fo:font-size": "18pt"})
        paragraph("caption", "Drawing", {**center, "fo:margin-bottom": "3mm"}, {"fo:font-size": "12pt"})
        paragraph("table", "Table Contents", regular, {"fo:font-size": "12pt"})
        paragraph("code", "Консольный вывод", regular, mono, regular, mono)
        college = "Основной текст на титульной" in self.imported
        for level in range(1, 4):
            heading = {**body, "fo:margin-top": "10mm" if level == 1 else "5mm",
                       "fo:margin-bottom": "8mm" if level == 1 else "2mm", "fo:text-align": "start",
                       "fo:keep-with-next": "always", "fo:line-height": "100%" if level == 1 else "150%"}
            if self.course and level == 1:
                heading.update({"fo:text-align": "center", "fo:text-indent": "0mm",
                                "fo:margin-top": "0mm"})
            size = p["bodySize"] if self.course else 20 - 2*level
            paragraph(f"h{level}", "Heading " + str(level + int(college)), heading,
                      {"fo:font-size": f"{size}pt", "fo:font-weight": "bold",
                       "fo:text-transform": "uppercase" if self.course and level == 1 else "none"})
        self.style("folio", "paragraph", "SARH_base", center)
        self.style("printed", "text", text={"fo:color": "#000000", "style:text-underline-style": "none"})
        self.style("front", "paragraph", "SARH_cover", {"fo:margin-bottom": "3mm"})
        self.style("frontTitle", "paragraph", "SARH_title", {"fo:margin-top": "7mm", "fo:margin-bottom": "7mm"})
        self.style("frontReport", "paragraph", "SARH_report", {"fo:margin-top": "7mm", "fo:margin-bottom": "7mm"})
        self.style("picture", "paragraph", "SARH_base", {**center, "fo:keep-with-next": "always"})
        self.style("details", "paragraph", "SARH_base", regular, {"fo:font-size": "13pt"})
        self.style("topic", "paragraph", "SARH_title", text={"fo:font-size": "16pt"})
        self.style("item", "paragraph", "SARH_body", {"fo:text-indent": "0mm"})
        self.style("listing", "paragraph", "SARH_base", {**regular, "fo:keep-with-next": "always"},
                   {"fo:font-size": "12pt", "fo:font-weight": "bold"})
        self.style("line", "paragraph", "SARH_code", {"fo:text-align": "end"}, {"fo:color": "#64686b"})
        self.style("toc", "paragraph", "SARH_base", center, {"fo:font-size": "16pt", "fo:font-weight": "bold"})
        style = self.style("contents", "paragraph", "SARH_base", {**regular, "fo:line-height": "130%"})
        toc = style.find("style:paragraph-properties", NS)
        add(add(toc, "style:tab-stops"), "style:tab-stop",
            {"style:type": "right", "style:position": f"{self.width - 1}mm", "style:leader-style": "dotted"})
        for key, props in (("bold", {"fo:font-weight": "bold"}), ("italic", {"fo:font-style": "italic"}),
                           ("strike", {"style:text-line-through-style": "solid"}), ("mono", mono),
                           ("keyword", {"fo:color": "#174d80", "fo:font-weight": "bold"}),
                           ("comment", {"fo:color": "#2c6856"}), ("literal", {"fo:color": "#8f3535"})):
            self.style(key, "text", text=props)
        self.style("image", "graphic", props={"style:vertical-pos": "top",
                   "style:vertical-rel": "baseline", "style:wrap": "none"})
        self.style("wide", "table", props={"style:width": f"{self.width}mm", "table:align": "margins"})
        self.style("authors", "table", props={"style:width": f"{self.width - 11}mm",
                   "fo:margin-left": "6.5mm", "table:align": "left"})
        self.style("meta", "table-cell", props={"fo:border": "none", "fo:padding": "1mm"})
        self.style("grid", "table-cell", props={"fo:border": "0.5pt solid #222222", "fo:padding": "1mm"})
        self.style("blank", "table-cell", props={"fo:border": "none", "fo:padding": "0.4mm"})
        for key, ratio in (("short", 31), ("long", 69), ("linenum", 9), ("source", 91), ("equal", 1)):
            self.style(key, "table-column", props={"style:rel-column-width": str(ratio) + "*", "style:column-width": f"{self.width*ratio/100:.2f}mm"})
        for key in ("dash", "number"):
            node = add(self.styles, "text:list-style", {"style:name": "SARH_" + key})
            if key == "number":
                level = add(node, "text:list-level-style-number", {"text:level": 1, "style:num-format": "1",
                                                                    "style:num-suffix": "."})
            else:
                level = add(node, "text:list-level-style-bullet", {"text:level": 1, "text:bullet-char": "–"})
            add(level, "style:list-level-properties", {"text:space-before": f"{p['indentMm']}mm",
                                                       "text:min-label-width": "8mm"})

    def para(self, parent, key, value="", level=0, master=None):
        if master:
            name = master + "_" + key
            if name not in self.masters:
                self.style(name, "paragraph", "SARH_" + key, master=master)
                self.masters.add(name)
            key = name
        attrs = {"text:style-name": "SARH_" + key}
        if level:
            attrs["text:outline-level"] = level
        line = add(parent, "text:h" if level else "text:p", attrs)
        write(line, value)
        return line

    def picture(self, line, span, logo=False):
        name = span["image"]
        w, h = span["width"], span["height"]
        scale = min(25 / w, 18 / h) if logo else min(self.width / w, 175 / h, 25.4 / 96)
        frame = add(line, "draw:frame", {"draw:style-name": "SARH_image", "text:anchor-type": "as-char", "draw:name": name,
                    "svg:width": f"{w*scale:.2f}mm", "svg:height": f"{h*scale:.2f}mm"})
        add(frame, "draw:image", {"xlink:type": "simple", "xlink:href": "Pictures/" + name,
                                  "xlink:show": "embed", "xlink:actuate": "onLoad"})
        self.images.append(name)

    def spans(self, line, spans):
        for span in spans:
            if "image" in span:
                self.picture(line, span)
                continue
            parent = line
            if span.get("link"):
                parent = add(line, "text:a", {"xlink:type": "simple", "xlink:href": span["link"]})
            for key in ("bold", "italic", "mono", "strike"):
                if span.get(key):
                    parent = add(parent, "text:span", {"text:style-name": "SARH_" + key})
            write(parent, span["text"])

    def table(self, columns, style="wide"):
        self.table_no += 1
        table = add(self.body, "table:table", {"table:name": "Table" + str(self.table_no),
                                                "table:style-name": "SARH_" + style})
        for key in columns:
            add(table, "table:table-column", {"table:style-name": "SARH_" + key})
        return table

    def cell(self, row, key, value="", grid=False):
        style = "grid" if grid else "meta" if key == "details" else "blank"
        cell = add(row, "table:table-cell", {"office:value-type": "string",
                                             "table:style-name": "SARH_" + style})
        return self.para(cell, key, value)

    def cover(self):
        p = self.p
        lab = p["coverStyle"] == "lab" and bool(p["number"])
        topic = "# ЛАБОРАТОРНАЯ РАБОТА № {{number}}\nпо теме\n" if lab else ""
        default = ("{{ministry}}\n{{institution}}\n\n\n{{department}}\n{{discipline}}\n\n\n"
                   "{{report}}\n\n\n" + topic + "# {{title}}\n\n\n"
                   "Выполнил студент | {{author}}\nКурс | {{course}}\nГруппа | {{group}}\n"
                   "Специальность | {{specialty}}\nВариант | {{variant}}\nДата | {{workDate}}\n"
                   "Проверил | {{reviewer}}\n\n\n\n{{city}} {{year}} г.")
        if self.course:
            default = default.replace("{{report}}\n\n\n", "{{report}}\nпо теме\n").replace("Проверил |", "Руководитель |")
        if self.logo or p["topMm"] + p["bottomMm"] > 55:
            default = default.replace("\n\n\n", "\n\n")
        custom = self.map.get("coverLines", "").strip()
        fields = {k: str(p[k]) for k in ("ministry", "institution", "department", "discipline", "report",
                  "title", "number", "author", "group", "course", "specialty", "variant", "workDate",
                  "reviewer", "city", "year")}
        if not custom:
            if fields["number"] and not lab:
                fields["report"] += " № " + fields["number"]
            if fields["city"]:
                fields["city"] += ","
        first = "Cover"
        if "image" in self.logo:
            self.picture(self.para(self.body, "cover", master=first), self.logo, True)
            first = None
        details = None
        for raw in (custom or default).splitlines():
            def fill(text):
                return re.sub(r"\{\{(\w+)\}\}", lambda m: fields.get(m[1], m[0]), text).strip()
            if "|" in raw:
                left, right = map(fill, raw.split("|", 1))
                if not right and not custom:
                    continue
                if first:
                    self.para(self.body, "cover", master=first)
                    first = None
                if details is None:
                    details = self.table(["short", "long"], "authors")
                row = add(details, "table:table-row")
                self.cell(row, "details", left)
                self.cell(row, "details", right)
            else:
                details = None
                value = fill(raw.removeprefix("# "))
                if not custom and not value and first:
                    continue
                if raw and not value:
                    continue
                key = "title" if raw.startswith("# ") else "cover"
                if not custom and raw == "по теме":
                    key = "topic"
                if not custom and raw == "{{report}}":
                    key = "report"
                self.para(self.body, key, value, master=first)
                first = None

    def toc(self):
        headings = [(i, b) for i, b in enumerate(self.blocks)
                    if 0 < b.get("level", 0) <= max(1, self.p["tocDepth"])]
        if not self.p["toc"] or not headings:
            return False
        self.para(self.body, "toc", "СОДЕРЖАНИЕ" if self.course else "Содержание", master="Report")
        for i, item in headings:
            name = item.setdefault("bookmark", f"Section{i}")
            line = self.para(self.body, "contents", "    " * (item["level"] - 1))
            link = add(line, "text:a", {"xlink:type": "simple", "xlink:href": "#" + name,
                                        "text:style-name": "SARH_printed", "text:visited-style-name": "SARH_printed"})
            write(link, "".join(s.get("text", "") for s in item["spans"]))
            add(line, "text:tab")
            add(line, "text:bookmark-ref", {"text:ref-name": name, "text:reference-format": "page"})
        return True

    def fill(self):
        if self.p["cover"]:
            self.cover()
        elif self.blocks[0].get("front"):
            # Only a marked first page imported from a Writer cover is eligible.
            end = next((i for i, b in enumerate(self.blocks) if not b.get("front")), len(self.blocks))
            front = self.blocks[:end]
            if all("spans" in b and not b.get("level") for b in front):
                self.blocks = self.blocks[end:]
                topic = False
                for i, block in enumerate(front):
                    spans = block["spans"]
                    value = "".join(s.get("text", "") for s in spans).lower()
                    key = "frontTitle" if topic else "front"
                    if value.startswith(("отчет по ", "отчёт по ")):
                        key = "frontReport"
                    line = self.para(self.body, key, master="Cover" if i == 0 else None)
                    self.spans(line, spans)
                    topic = value.startswith("по теме")
        # Introductory sections are printed ahead of the contents and have
        # no entry in it. Count enabled sections, not rendered sheets.
        lead = self.p["beforeToc"] if self.p["toc"] else 0
        if lead:
            starts = [i for i, block in enumerate(self.blocks) if "bookmark" in block]
            split = starts[lead] if lead < len(starts) else len(self.blocks)
            intro, self.blocks = self.blocks[:split], self.blocks[split:]
            self.sections(intro, True)
        self.toc()
        self.sections(self.blocks, self.p["chapterBreaks"])

    def sections(self, blocks, separate):
        begin = True
        listing = None
        listing_start = False
        items = None
        for b in blocks:
            if separate and (b.get("bookmark","").startswith("SARH") or b.get("level") == 1):
                begin = True
                items = None
                listing = None
                listing_start = False
            key = "body"
            spans = b.get("spans", [])
            text = "".join(s.get("text", "") for s in spans)
            level = b.get("level", 0)
            caption = ""
            if "code" not in b:
                listing = None
                listing_start = bool(re.match(r"^Листинг\s+\d+", text))
            if "list" not in b:
                items = None
            if begin and any(k in b for k in ("rows", "list", "code")):
                self.para(self.body, "body", master="Report")
                begin = False
            if "rows" in b:
                table = self.table(["equal"] * len(b["rows"][0]))
                for i, cells in enumerate(b["rows"]):
                    row = add(table if i else add(table, "table:table-header-rows"), "table:table-row")
                    for cell in cells:
                        self.spans(self.cell(row, "table", grid=True), cell)
                continue
            if "code" in b:
                if listing_start:
                    if listing is None:
                        listing = self.table(["linenum", "source"])
                        count = 0
                    count += 1
                    row = add(listing, "table:table-row")
                    self.cell(row, "line", count)
                    line = self.cell(row, "code")
                    self.source(line, b["code"])
                else:
                    line = self.para(self.body, "code", b["code"])
                continue
            parent = self.body
            if level:
                key = "h" + str(min(level, 3))
            elif "list" in b:
                key = "item"
                if items is None or b["listStart"]:
                    items = add(parent, "text:list", {"text:style-name": "SARH_" + b["list"]})
                parent = add(items, "text:list-item")
            elif listing_start:
                key = "listing"
            elif len(spans) == 1 and "image" in spans[0]:
                key = "picture"
                caption = spans[0]["alt"]
            line = self.para(parent, key, level=level, master="Report" if begin else None)
            begin = False
            if "bookmark" in b:
                add(line, "text:bookmark", {"text:name": b["bookmark"]})
            self.spans(line, spans)
            if caption:
                self.para(parent, "caption", caption)

    token = re.compile(r'(?P<comment>//.*|/\*.*?\*/)|(?P<literal>"(?:[^"\\]|\\.)*"|\b\d+\b)|'
                       r'(?P<keyword>#\w+|\b(?:auto|class|const|constexpr|struct|void|int|double|float|bool|'
                       r'char|return|if|else|for|while|switch|case|break|namespace|using|public|private|'
                       r'protected|virtual|override|template|typename|true|false|nullptr|static)\b)')

    def source(self, line, source):
        offset = 0
        if self.p["codeStyle"] == "color":
            for token in self.token.finditer(source):
                write(line, source[offset:token.start()])
                write(add(line, "text:span", {"text:style-name": "SARH_" + token.lastgroup}), token[0])
                offset = token.end()
        write(line, source[offset:])

    def save(self):
        self.fill()
        manifest = ET.Element(q("manifest:manifest"), {q("manifest:version"): "1.3"})

        def register(path, mime):
            add(manifest, "manifest:file-entry", {"manifest:full-path": path, "manifest:media-type": mime})

        def xml(root):
            return ET.tostring(root, encoding="utf-8", xml_declaration=True)

        with zipfile.ZipFile("report.odt", "w", zipfile.ZIP_DEFLATED) as out:
            out.writestr("mimetype", MIME, zipfile.ZIP_STORED)
            register("/", MIME)
            for name, node in (("styles.xml", self.styles_doc), ("content.xml", self.content)):
                out.writestr(name, xml(node))
                register(name, "text/xml")
            for image in self.images:
                out.write(image, "Pictures/" + image)
                register("Pictures/" + image, "image/png")
            out.writestr("META-INF/manifest.xml", xml(manifest))


if __name__ == "__main__":
    try:
        Report(json.loads(Path("data.json").read_text(encoding="utf-8"))).save()
    except (OSError, KeyError, ValueError, ET.ParseError, zipfile.BadZipFile, RuntimeError) as error:
        sys.exit("Не удалось подготовить стили Writer. " + str(error))
