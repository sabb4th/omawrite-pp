#include "previewbuilder.h"
#include "codehighlighter.h"
#include "contentblocks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QUrl>
#include <md4c.h>

namespace {
QString str(const MD_ATTRIBUTE &a) {
    return QString::fromUtf8(a.text, a.size);
}

// Render only elements we construct. Neither raw Markdown HTML nor arbitrary
// URLs are passed through to Chromium.
struct Renderer {
    QByteArray input;
    QString root;
    QStringList *dependencies;
    QList<int> bytes{0}, positions{0};
    QList<PreviewPiece> pieces;
    int depth = 0, first = -1, last = -1, imageDepth = 0, budget = 16 * 1024 * 1024;
    QString html, lang, code, alt, image;
    bool codeBlock = false;

    Renderer(const QString &text, const QString &file, QStringList *files)
        : input(text.toUtf8()), dependencies(files) {
        if (!file.isEmpty())
            root = QFileInfo(file).canonicalPath();
        for (int i = 0; i < text.size(); ++i)
            if (text[i] == '\n')
                positions.append(i + 1);
        for (int i = 0; i < input.size(); ++i)
            if (input[i] == '\n')
                bytes.append(i + 1);
    }

    void locate(const char *p) {
        // MD4C also provides synthetic text (e.g. inserted newlines).
        const auto offset = quintptr(p) - quintptr(input.constData());
        if (offset >= quintptr(input.size()))
            return;
        const int line = std::upper_bound(bytes.cbegin(), bytes.cend(), int(offset)) - bytes.cbegin() - 1;
        if (first < 0)
            first = line;
        last = qMax(last, line);
    }

    QString localImage(const QString &path) {
        const QUrl url(path);
        if (root.isEmpty() || !url.isRelative() || !url.authority().isEmpty())
            return {};
        const auto relative = url.path(QUrl::FullyDecoded);
        if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.contains(QChar::Null))
            return {};
        const QFileInfo info(QDir(root), relative);
        const QString canonical = info.canonicalFilePath();
        if (!canonical.isEmpty() && !canonical.startsWith(root == "/" ? root : root + '/'))
            return {};
        // Collect actual Markdown image targets here, after MD4C has resolved
        // reference links. Missing files can appear later in a watched folder.
        if (dependencies && dependencies->size() < 256 && !info.isDir()) {
            const auto target = canonical.isEmpty()
                ? ContentBlocks::localPath(root, root, relative) : canonical;
            if (!target.isEmpty() && !dependencies->contains(target))
                dependencies->append(target);
        }
        if (canonical.isEmpty() || !info.isFile() || info.size() > qMin(budget, 6 * 1024 * 1024))
            return {};
        QFile file(canonical);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        QImageReader probe(&file);
        const auto mime = probe.format().toLower();
        const QSize size = probe.size();
        if ((mime != "png" && mime != "jpeg" && mime != "webp" && mime != "gif")
                || !size.isValid() || qint64(size.width()) * size.height() > 32000000 || !file.seek(0))
            return {};
        const auto data = file.read(budget + 1);
        if (data.size() > budget)
            return {};
        budget -= data.size();
        return "data:image/" + QString::fromLatin1(mime) + ";base64," + QString::fromLatin1(data.toBase64());
    }

    void block(MD_BLOCKTYPE type, void *detail, bool open) {
        if (type == MD_BLOCK_DOC)
            return;
        if (open && depth++ == 0) {
            first = -1;
            html.clear();
        }
        QString tag, attrs;
        switch (type) {
        case MD_BLOCK_UL: tag = "ul"; break;
        case MD_BLOCK_OL: {
            tag = "ol";
            const auto start = static_cast<MD_BLOCK_OL_DETAIL *>(detail)->start;
            if (start != 1) attrs = QStringLiteral(" start=\"%1\"").arg(start);
            break;
        }
        case MD_BLOCK_LI: {
            tag = "li";
            auto *item = static_cast<MD_BLOCK_LI_DETAIL *>(detail);
            if (item->is_task)
                attrs = item->task_mark == ' ' ? " class=\"task\"" : " class=\"task done\"";
            break;
        }
        case MD_BLOCK_H: tag = "h" + QString::number(static_cast<MD_BLOCK_H_DETAIL *>(detail)->level); break;
        case MD_BLOCK_QUOTE: tag = "blockquote"; break;
        case MD_BLOCK_ADMONITION: {
            tag = "aside";
            attrs = " class=\"alert\"";
            break;
        }
        case MD_BLOCK_FOOTNOTE_DEF_SECTION: tag = "ol"; break;
        case MD_BLOCK_FOOTNOTE_DEF: tag = "li"; break;
        case MD_BLOCK_HR: if (open) html += "<hr>"; break;
        case MD_BLOCK_P: tag = "p"; break;
        case MD_BLOCK_TABLE: tag = "table"; break;
        case MD_BLOCK_THEAD: tag = "thead"; break;
        case MD_BLOCK_TBODY: tag = "tbody"; break;
        case MD_BLOCK_TR: tag = "tr"; break;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: {
            tag = type == MD_BLOCK_TH ? "th" : "td";
            const auto align = static_cast<MD_BLOCK_TD_DETAIL *>(detail)->align;
            if (align == MD_ALIGN_LEFT) attrs = " align=\"left\"";
            if (align == MD_ALIGN_RIGHT) attrs = " align=\"right\"";
            if (align == MD_ALIGN_CENTER) attrs = " align=\"center\"";
            break;
        }
        case MD_BLOCK_CODE: {
            auto *fence = static_cast<MD_BLOCK_CODE_DETAIL *>(detail);
            codeBlock = open;
            if (open) {
                code.clear();
                lang = str(fence->lang);
                if (fence->lang.size) locate(fence->lang.text);
            } else {
                if (depth == 1 && lang.isEmpty() && fence->fence_char && first > 0)
                    --first;
                html += "<pre><code>" + CodeHighlighter::render(code, lang) + "</code></pre>";
            }
            break;
        }
        default: tag = "div"; break;
        }
        if (!tag.isEmpty())
            html += open ? "<" + tag + attrs + ">" : "</" + tag + ">";
        if (!open && --depth == 0) {
            if (first < 0) {
                first = qMin(last + 1, int(bytes.size() - 1));
                while (first + 1 < bytes.size() && bytes[first + 1] == bytes[first] + 1)
                    ++first;
                last = first;
            }
            const int start = pieces.isEmpty() ? 0 : pieces.last().start;
            pieces.append({qMax(start, positions[first]), html});
        }
    }

    void span(MD_SPANTYPE type, void *detail, bool open) {
        if (type == MD_SPAN_IMG) {
            if (open && ++imageDepth == 1) {
                auto *img = static_cast<MD_SPAN_IMG_DETAIL *>(detail);
                locate(img->src.text);
                image = localImage(str(img->src));
                alt.clear();
            } else if (!open && --imageDepth == 0) {
                if (!image.isEmpty())
                    html += "<img src=\"" + image + "\" alt=\"" + alt.toHtmlEscaped() + "\">";
                else
                    html += "<span class=\"missing\">▧ " + alt.toHtmlEscaped() + "</span>";
            }
            return;
        }
        if (imageDepth)
            return;
        QString tag, attrs;
        switch (type) {
        case MD_SPAN_FOOTNOTE_REF:
            if (open)
                html += "<sup>" + QString::number(static_cast<MD_SPAN_FOOTNOTE_REF_DETAIL *>(detail)->id) + "</sup>";
            return;
        case MD_SPAN_EM: tag = "em"; break;
        case MD_SPAN_STRONG: tag = "strong"; break;
        case MD_SPAN_CODE: tag = "code"; break;
        case MD_SPAN_DEL: tag = "del"; break;
        case MD_SPAN_MARK: tag = "mark"; break;
        case MD_SPAN_A: {
            tag = "a";
            auto *link = static_cast<MD_SPAN_A_DETAIL *>(detail);
            const auto destination = str(link->href);
            const auto scheme = QUrl(destination).scheme();
            if (scheme == "http" || scheme == "https" || scheme == "mailto" || destination.startsWith('#'))
                attrs = " href=\"" + destination.toHtmlEscaped() + "\"";
            break;
        }
        case MD_SPAN_WIKILINK: tag = "span"; attrs = " class=\"wiki\""; break;
        case MD_SPAN_LATEXMATH: tag = "span"; attrs = " class=\"math\""; break;
        case MD_SPAN_LATEXMATH_DISPLAY: tag = "span"; attrs = " class=\"math display\""; break;
        default: tag = "span"; break;
        }
        html += open ? "<" + tag + attrs + ">" : "</" + tag + ">";
    }

    void text(MD_TEXTTYPE type, const char *p, unsigned n) {
        locate(p);
        const auto value = QString::fromUtf8(p, n);
        if (imageDepth) alt += value;
        else if (codeBlock) code += value;
        else if (type == MD_TEXT_BR) html += "<br>";
        else if (type == MD_TEXT_SOFTBR) html += '\n';
        else if (type == MD_TEXT_ENTITY) html += value;
        else html += value.toHtmlEscaped();
    }
};
}

QList<PreviewPiece> PreviewBuilder::render(const QString &expanded, const QString &filePath,
                                           QStringList *dependencies) {
    Renderer r(expanded, filePath, dependencies);
    MD_PARSER parser{};
    parser.flags = MD_DIALECT_GITHUB | MD_FLAG_NOHTML | MD_FLAG_LATEXMATHSPANS
                 | MD_FLAG_WIKILINKS | MD_FLAG_HIGHLIGHT;
    parser.enter_block = [](MD_BLOCKTYPE t, void *d, void *ctx) { static_cast<Renderer *>(ctx)->block(t, d, true); return 0; };
    parser.leave_block = [](MD_BLOCKTYPE t, void *d, void *ctx) { static_cast<Renderer *>(ctx)->block(t, d, false); return 0; };
    parser.enter_span = [](MD_SPANTYPE t, void *d, void *ctx) { static_cast<Renderer *>(ctx)->span(t, d, true); return 0; };
    parser.leave_span = [](MD_SPANTYPE t, void *d, void *ctx) { static_cast<Renderer *>(ctx)->span(t, d, false); return 0; };
    parser.text = [](MD_TEXTTYPE t, const char *p, MD_SIZE n, void *ctx) { static_cast<Renderer *>(ctx)->text(t, p, n); return 0; };
    if (md_parse(r.input.constData(), r.input.size(), &parser, &r))
        return {{0, "<pre>" + expanded.toHtmlEscaped() + "</pre>"}};
    return r.pieces;
}
