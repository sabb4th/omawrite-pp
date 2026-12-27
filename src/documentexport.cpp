#include "documentexport.h"
#include "contentblocks.h"
#include "previewbuilder.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QTextList>
#include <QTextTable>
#include <QXmlStreamReader>
#include <QtConcurrent/QtConcurrentRun>
#include <zip.h>

namespace {
bool supported(const QString &format) {
    return format == "md" || format == "pdf" || format == "html" || format == "odt" || format == "docx";
}

QString render(const QString &expanded, const QString &path) {
    const auto pieces = PreviewBuilder::render(expanded, path);
    QString html = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" "
        "content=\"width=device-width,initial-scale=1\"><title>%1</title>"
        "<style>body{max-width:44em;margin:3em auto;padding:0 6%;line-height:1.55}"
        "pre{overflow:auto;padding:1em;background:#f4f4f4}img{max-width:100%;height:auto}"
        "table{border-collapse:collapse}th,td{padding:.35em .7em;border:1px solid #aaa}"
        "blockquote{border-left:3px solid #ccc;padding-left:1em}"
        ".tok-keyword,.tok-type{color:#594ac9}.tok-string{color:#287247}.tok-comment{color:#777}"
        ".math{font-family:monospace}.display{display:block;text-align:center}"
        "</style></head><body>\n").arg(QFileInfo(path).completeBaseName().toHtmlEscaped());
    for (const auto &piece : pieces) html += piece.html + '\n';
    html.replace("<li class=\"task\">", "<li>☐ ").replace("<li class=\"task done\">", "<li>☑ ");
    return html + "</body></html>";
}

bool saveZip(const QMap<QString, QByteArray> &entries, QIODevice &out) {
    QTemporaryDir dir;
    if (!dir.isValid()) return false;
    const auto name = dir.filePath("export.docx");
    auto *archive = zip_open(QFile::encodeName(name).constData(), ZIP_CREATE | ZIP_EXCL, nullptr);
    if (!archive) return false;
    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
        auto *source = zip_source_buffer(archive, it.value().constData(), it.value().size(), 0);
        if (!source || zip_file_add(archive, it.key().toUtf8().constData(), source, ZIP_FL_ENC_UTF_8) < 0) {
            if (source) zip_source_free(source);
            zip_discard(archive);
            return false;
        }
    }
    if (zip_close(archive) != 0) {
        zip_discard(archive);
        return false;
    }
    QFile zip(name);
    if (!zip.open(QIODevice::ReadOnly)) return false;
    const auto bytes = zip.readAll();
    return !bytes.isEmpty() && bytes.size() == zip.size() && out.write(bytes) == bytes.size();
}

QString xmlText(QString text) {
    static const QRegularExpression invalid(QStringLiteral("[\\x00-\\x08\\x0B\\x0C\\x0E-\\x1F\\x{FFFE}\\x{FFFF}]"));
    text.remove(invalid);
    return text.toHtmlEscaped();
}

// Generate only the OOXML parts actually referenced by the document.
struct WordDocument {
    QMap<QString, QByteArray> entries;
    QString relationships;
    int nextId = 1;
    int imageBytes = 0;
    bool ok = true;

    QString relation(const QString &kind, const QString &target, bool external = false) {
        const QString id = "rId" + QString::number(nextId++);
        relationships += QStringLiteral("<Relationship Id=\"%1\" Type=\"http://schemas.openxmlformats.org/"
                                    "officeDocument/2006/relationships/%2\" Target=\"%3\"%4/>")
                .arg(id, kind, xmlText(target), external ? " TargetMode=\"External\"" : "");
        return id;
    }

    QString image(const QString &uri) {
        if (!uri.startsWith("data:image/") || !uri.contains(";base64,")) {
            ok = false;
            return {};
        }
        const QImage image = QImage::fromData(QByteArray::fromBase64(uri.mid(uri.indexOf(',') + 1).toLatin1()));
        if (image.isNull()) {
            ok = false;
            return {};
        }
        const QString serial = QString::number(nextId);
        const QString path = "media/image" + serial + ".png";
        auto &png = entries["word/" + path];
        QBuffer buffer(&png);
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")
                || png.size() > 64 * 1024 * 1024 - imageBytes) {
            ok = false;
            return {};
        }
        imageBytes += png.size();
        const auto size = image.size().boundedTo(QSize(600, 860));
        const auto display = image.size().scaled(size, Qt::KeepAspectRatio);
        return QStringLiteral(
            "<w:r><w:drawing><wp:inline><wp:extent cx=\"%1\" cy=\"%2\"/>"
            "<wp:docPr id=\"%3\" name=\"Image %3\"/><a:graphic><a:graphicData "
            "uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">"
            "<pic:pic><pic:nvPicPr><pic:cNvPr id=\"%3\" name=\"Image %3\"/>"
            "<pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip r:embed=\"%4\"/>"
            "<a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr>"
            "<a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"%1\" cy=\"%2\"/></a:xfrm>"
            "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic>"
            "</a:graphicData></a:graphic></wp:inline></w:drawing></w:r>")
            .arg(qMax(1, display.width()) * 9525).arg(qMax(1, display.height()) * 9525)
            .arg(serial, relation("image", path));
    }

    QString paragraph(const QTextBlock &block) {
        const int heading = block.blockFormat().headingLevel();
        QString out = "<w:p>";
        if (heading)
            out += QStringLiteral("<w:pPr><w:pStyle w:val=\"Heading%1\"/></w:pPr>").arg(heading);
        if (auto *list = block.textList()) {
            auto label = list->itemText(block);
            if (label.isEmpty()) label = "•";
            out += "<w:r><w:t xml:space=\"preserve\">" + xmlText(label) + " </w:t></w:r>";
        }
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            if (format.isImageFormat()) {
                out += image(format.toImageFormat().name());
                continue;
            }
            const auto href = format.anchorHref();
            const bool link = href.startsWith("https://") || href.startsWith("http://") || href.startsWith("mailto:");
            if (link)
                out += "<w:hyperlink r:id=\"" + relation("hyperlink", href, true) + "\">";
            out += "<w:r><w:rPr>";
            if (link) out += "<w:color w:val=\"14579A\"/><w:u w:val=\"single\"/>";
            if (format.fontWeight() >= QFont::DemiBold) out += "<w:b/>";
            if (format.fontItalic()) out += "<w:i/>";
            if (format.fontStrikeOut()) out += "<w:strike/>";
            if (format.fontFixedPitch()) out += "<w:rFonts w:ascii=\"Courier New\"/>";
            out += "</w:rPr><w:t xml:space=\"preserve\">";
            out += xmlText(fragment.text()).replace(QChar::LineSeparator, "</w:t><w:br/><w:t xml:space=\"preserve\">");
            out += "</w:t></w:r>";
            if (link) out += "</w:hyperlink>";
        }
        return out + "</w:p>";
    }

    QString table(QTextTable *table) {
        QString out = "<w:tbl><w:tblPr><w:tblBorders>";
        for (const auto edge : {"top", "bottom", "left", "right", "insideH", "insideV"})
            out += QStringLiteral("<w:%1 w:val=\"single\" w:sz=\"4\" w:color=\"BBBBBB\"/>").arg(edge);
        out += "</w:tblBorders></w:tblPr><w:tblGrid>";
        out += QStringLiteral("<w:gridCol w:w=\"%1\"/>").arg(9000 / qMax(1, table->columns())).repeated(table->columns());
        out += "</w:tblGrid>";
        for (int r = 0; r < table->rows(); ++r) {
            out += "<w:tr>";
            for (int c = 0; c < table->columns(); ++c) {
                const auto cell = table->cellAt(r, c);
                out += "<w:tc>";
                for (auto it = cell.begin(); it != cell.end(); ++it)
                    if (it.currentBlock().isValid()) out += paragraph(it.currentBlock());
                out += "</w:tc>";
            }
            out += "</w:tr>";
        }
        return out + "</w:tbl>";
    }

    bool write(QTextDocument &document, QIODevice &out) {
        entries["[Content_Types].xml"] =
            "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"png\" ContentType=\"image/png\"/>"
            "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
            "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
            "</Types>";
        entries["_rels/.rels"] =
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
            "Target=\"word/document.xml\"/></Relationships>";
        relation("styles", "styles.xml");
        QString styles = "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";
        for (int i = 1; i <= 6; ++i)
            styles += QStringLiteral("<w:style w:type=\"paragraph\" w:styleId=\"Heading%1\">"
                "<w:name w:val=\"heading %1\"/><w:pPr><w:keepNext/><w:outlineLvl w:val=\"%2\"/></w:pPr>"
                "<w:rPr><w:b/><w:sz w:val=\"%3\"/></w:rPr></w:style>").arg(i).arg(i - 1).arg(48 - i * 4);
        entries["word/styles.xml"] = (styles + "</w:styles>").toUtf8();
        QString body = "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
            "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
            "xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" "
            "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
            "xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><w:body>";
        for (auto it = document.rootFrame()->begin(); !it.atEnd() && ok; ++it) {
            if (auto *tab = qobject_cast<QTextTable *>(it.currentFrame())) body += table(tab);
            else if (it.currentBlock().isValid()) body += paragraph(it.currentBlock());
        }
        entries["word/document.xml"] = (body + "</w:body></w:document>").toUtf8();
        entries["word/_rels/document.xml.rels"] =
            ("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
             + relationships + "</Relationships>").toUtf8();
        return ok && saveZip(entries, out);
    }
};

bool serialize(const QString &format, const QString &expanded, const QString &path, QIODevice &out) {
    if (format == "md" || format == "html") {
        const auto bytes = (format == "md" ? expanded : render(expanded, path)).toUtf8();
        return out.write(bytes) == bytes.size();
    }
    QTextDocument document;
    document.setHtml(render(expanded, path));
    if (format == "pdf") {
        QPdfWriter pdf(&out);
        pdf.setTitle(QFileInfo(path).completeBaseName());
        pdf.setCreator("Omawrite++");
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setPageMargins(QMarginsF(20, 20, 20, 20), QPageLayout::Millimeter);
        document.print(&pdf);
        return true;
    }
    if (format == "docx") return WordDocument{}.write(document, out);
    if (format == "odt") {
        QBuffer buffer;
        QTextDocumentWriter writer(&buffer, "ODF");
        if (!writer.write(&document)) return false;
        return !buffer.data().isEmpty() && out.write(buffer.data()) == buffer.data().size();
    }
    return false;
}
} // namespace

DocumentExport::DocumentExport(QObject *parent) : QObject(parent) {
    connect(&previewJob, &QFutureWatcher<bool>::finished, this, [this] {
        if (previewJob.result())
            emit pdfReady(QUrl::fromLocalFile(previewDir->filePath("preview.pdf")));
        else
            emit status(tr("Could not export %1.").arg("PDF"));
    });
    connect(&picker, &PortalFilePicker::cancelled, this, [this] { pendingText.clear(); });
    connect(&picker, &PortalFilePicker::failed, this, [this](const QString &error) {
        pendingText.clear();
        emit status(error);
    });
    connect(&picker, &PortalFilePicker::saveSelected, this, [this](const QUrl &url) {
        if (!url.isLocalFile() || job.isRunning()) return;
        const QString path = url.toLocalFile();
        outputName = QFileInfo(path).fileName();
        job.setFuture(QtConcurrent::run([source = std::move(pendingText), origin = pendingOrigin,
                                         format = pendingFormat, path] {
            return write(source, origin, format, path);
        }));
    });
    connect(&job, &QFutureWatcher<bool>::finished, this, [this] {
        emit status(job.result() ? tr("Exported %1").arg(outputName)
                                 : tr("Could not export %1.").arg(outputName));
    });
    connect(&picker, &PortalFilePicker::openSelected, this, [this](const QUrl &url) {
        const auto text = readDocx(url.toLocalFile());
        if (text.isEmpty()) emit status(tr("Could not import %1.").arg(url.fileName()));
        else emit insertMarkdown(text);
    });
}

void DocumentExport::previewPdf(const QString &source, const QUrl &origin) {
    if (previewJob.isRunning()) return;
    previewDir = std::make_shared<QTemporaryDir>();
    previewJob.setFuture(QtConcurrent::run([dir = previewDir, source, origin] {
        return dir->isValid() && write(source, origin, "pdf", dir->filePath("preview.pdf"));
    }));
}

void DocumentExport::request(const QString &format, const QString &source, const QUrl &origin) {
    if (job.isRunning() || !supported(format)) return;
    pendingFormat = format;
    pendingText = source;
    pendingOrigin = origin;
    const auto file = QFileInfo(origin.toLocalFile());
    const auto folder = origin.isLocalFile() ? file.absoluteDir() : QDir::home();
    QString stem = origin.isLocalFile() ? file.completeBaseName() : tr("Untitled");
    if (format == "md") stem += "-expanded";
    picker.saveFile(QUrl::fromLocalFile(folder.filePath(stem + '.' + format)));
}

void DocumentExport::insertDocx(const QUrl &origin) {
    picker.openFile(origin.isLocalFile() ? QFileInfo(origin.toLocalFile()).absolutePath() : QDir::homePath());
}

QString DocumentExport::html(const QString &source, const QUrl &origin) {
    const auto path = origin.toLocalFile();
    return render(ContentBlocks{}.expand(source, path).text, path);
}

void DocumentExport::copy(const QString &source, const QUrl &origin, const QString &format) {
    if (!QGuiApplication::clipboard()) return;
    if (format == "md") {
        QGuiApplication::clipboard()->setText(ContentBlocks{}.expand(source, origin.toLocalFile()).text);
        emit status(tr("Copy Markdown"));
        return;
    }
    const QString markup = html(source, origin);
    auto *data = new QMimeData;
    data->setHtml(markup);
    if (format == "formatted") {
        QTextDocument text;
        text.setHtml(markup);
        data->setText(text.toPlainText());
    } else {
        data->setText(markup);
    }
    QGuiApplication::clipboard()->setMimeData(data);
    emit status(format == "formatted" ? tr("Copy formatted") : tr("Copied as HTML."));
}

bool DocumentExport::write(const QString &source, const QUrl &origin,
                           const QString &format, const QString &target) {
    const QFileInfo destination(target);
    if (!supported(format) || !destination.isAbsolute() || destination.isSymLink()
            || destination.suffix().toLower() != format || (destination.exists() && !destination.isFile()))
        return false;

    const QString input = origin.toLocalFile();
    const ContentBlocks::Result expanded = ContentBlocks{}.expand(source, input);
    const auto path = destination.exists() ? destination.canonicalFilePath()
                                          : destination.absoluteFilePath();
    const QFileInfo owner(input);
    if ((!input.isEmpty() && (path == owner.absoluteFilePath() || path == owner.canonicalFilePath()))
            || expanded.files.contains(path))
        return false;
    QSaveFile output(target);
    if (!output.open(QIODevice::WriteOnly) || !serialize(format, expanded.text, input, output))
        return false;
    if (format != "md" && output.pos() <= 0) return false;
    return output.commit();
}

QString DocumentExport::readDocx(const QString &fileName) {
    const QFileInfo info(fileName);
    if (!info.isFile() || info.suffix().toLower() != "docx" || info.size() > 64 * 1024 * 1024)
        return {};
    // Read just this entry. No extraction, external relationships, or macros.
    std::unique_ptr<zip_t, decltype(&zip_discard)> archive(
        zip_open(QFile::encodeName(fileName).constData(), ZIP_RDONLY, nullptr), zip_discard);
    if (!archive) return {};
    zip_stat_t stat;
    zip_stat_init(&stat);
    constexpr auto part = "word/document.xml";
    if (zip_stat(archive.get(), part, 0, &stat) || !(stat.valid & ZIP_STAT_SIZE)
            || !stat.size || stat.size > 8 * 1024 * 1024) return {};
    std::unique_ptr<zip_file_t, decltype(&zip_fclose)> input(zip_fopen(archive.get(), part, 0), zip_fclose);
    if (!input) return {};
    QByteArray data(stat.size, Qt::Uninitialized);
    for (zip_uint64_t total = 0; total < stat.size;) {
        const auto n = zip_fread(input.get(), data.data() + total, stat.size - total);
        if (n <= 0) return {};
        total += n;
    }
    if (zip_fclose(input.release()) != 0) return {};

    QXmlStreamReader xml(data);
    QString result, paragraph, cell;
    QStringList row;
    bool bold = false, italic = false, header = false, table = false, inParagraph = false;
    int heading = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD() || xml.isEntityReference()) return {};
        const auto name = xml.name();
        if (xml.isStartElement()) {
            if (name == u"tbl") {
                if (table) return {};
                table = header = true;
            } else if (name == u"p") {
                paragraph.clear();
                heading = 0;
                inParagraph = true;
            } else if (name == u"pStyle") {
                const auto style = xml.attributes().value("w:val").toString();
                if (style.startsWith("Heading", Qt::CaseInsensitive)) {
                    const int level = style.mid(7).toInt();
                    if (level >= 1 && level <= 6) heading = level;
                }
            } else if (name == u"r") {
                bold = italic = false;
            } else if (name == u"b") {
                bold = xml.attributes().value("w:val") != u"0";
            } else if (name == u"i") {
                italic = xml.attributes().value("w:val") != u"0";
            } else if (name == u"br") {
                paragraph += table ? " " : "  \n";
            } else if (name == u"tab") {
                paragraph += '\t';
            } else if (name == u"t" && inParagraph) {
                QString run = xml.readElementText();
                run.replace("\r", " ").replace("\n", " ").replace("\\", "\\\\");
                for (auto c : QStringLiteral("*_`[]|<>")) run.replace(c, QStringLiteral("\\") + c);
                if (italic) run = "*" + run + "*";
                if (bold && !heading) run = "**" + run + "**";
                paragraph += run;
            }
        } else if (xml.isEndElement()) {
            if (name == u"p") {
                inParagraph = false;
                if (table) {
                    if (!cell.isEmpty()) cell += ' ';
                    cell += paragraph;
                } else if (!paragraph.isEmpty()) {
                    // Imported literal text cannot activate a local inclusion.
                    if (paragraph.trimmed().startsWith('/')) paragraph.prepend('\\');
                    paragraph.replace("\n/", "\n\\/");
                    if (heading) result += QString(heading, '#') + ' ';
                    result += paragraph + "\n\n";
                }
            } else if (name == u"tc") {
                row.append(cell);
                cell.clear();
            } else if (name == u"tr") {
                result += "| " + row.join(" | ") + " |\n";
                if (header) result += '|' + QStringLiteral(" --- |").repeated(row.size()) + '\n';
                header = false;
                row.clear();
            } else if (name == u"tbl") {
                result += '\n';
                table = false;
            }
        }
    }
    return xml.hasError() ? QString{} : result.trimmed();
}
