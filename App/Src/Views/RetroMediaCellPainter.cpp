#include "Views/RetroMediaCellPainter.h"

#include <algorithm>

#include "Application/GDEThumbnailCache.h"
#include "Rendering/GDEPaintContext.h"
#include "Widgets/GDEWidgetSupport.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

constexpr float MarkSize = 16.0f;

// A small filled label (the "Current" mark): the text on the accent colour.
void DrawBadge(GDEPaintContext& context, GDEPoint at, float width, float height, const char* text)
{
    const GDERect box{at.x, at.y, width, height};
    context.FillRect(box, context.ResolveColor("@Accent"));
    context.DrawText(text, box, "ui", context.ResolveColor("@AccentText"), GDEAlignment::Center);
}

} // namespace

GDESize RetroMediaCellPainter::CellSize(float width)
{
    const float padding = std::max(1.0f, GDEWidgetSupport::Metric("padding"));
    const float line = std::max(1.0f, GDEWidgetSupport::Metric("rowHeight"));
    return {width, width + 3.0f * line + padding};
}

void RetroMediaCellPainter::Paint(GDEPaintContext& context, const GDERect& rect, GDEWidgetState state, GDEThumbnailCache& thumbnails,
                                  const RetroMediaCellLook& look)
{
    const float padding = std::max(1.0f, context.Metric("padding"));
    const float line = std::max(1.0f, context.Metric("rowHeight"));
    const Color text = context.PartTextColor("List.Row", state);
    const Color muted = context.ResolveColor("@TextMuted");
    const GDERect area{rect.x + padding, rect.y + padding, std::max(0.0f, rect.width - 2.0f * padding), std::max(0.0f, rect.width - 2.0f * padding)};

    bool drawn = false;
    std::string waiting;
    // A video or a manual: the kind's icon and its extension take the place of the thumbnail (nothing is decoded).
    if (!look.kindIcon.empty() && !area.IsEmpty())
    {
        const float icon = std::min(area.width, area.height) * 0.5f;
        context.DrawIcon(look.kindIcon, {area.x + (area.width - icon) * 0.5f, area.y + (area.height - icon) * 0.5f - line * 0.5f, icon, icon}, look.line2Warning ? muted : context.ResolveColor("@Accent"));
        context.DrawText(look.kindText.empty() ? look.placeholder : look.kindText, {area.x, area.y + (area.height + icon) * 0.5f - line * 0.5f, area.width, line}, "ui", muted, GDEAlignment::Center);
        drawn = true;
    }
    if (!drawn && !look.file.empty() && !area.IsEmpty())
    {
        const GDImageHandle image = thumbnails.Request(look.file, look.loader);
        if (image && image->IsValid())
        {
            const float scale = std::min({area.width / static_cast<float>(image->width), area.height / static_cast<float>(image->height), 1.0f});
            const float width = static_cast<float>(image->width) * scale;
            const float height = static_cast<float>(image->height) * scale;
            context.DrawBitmap(image, {area.x + (area.width - width) * 0.5f, area.y + (area.height - height) * 0.5f, width, height});
            drawn = true;
        }
        else
            waiting = thumbnails.StateOf(look.file) == GDEThumbnailState::Failed ? "Unreadable" : "Loading...";
    }
    if (!drawn && !area.IsEmpty())
        context.DrawText(waiting.empty() ? look.placeholder : waiting, area, "ui", muted, GDEAlignment::Center);

    // The marks in the corners of the picture area.
    if (look.configMismatch)
        context.DrawIcon("warning", {area.x, area.y, MarkSize, MarkSize}, context.ResolveColor("@Warning"));
    float right = area.Right() - MarkSize;
    if (look.locked)
    {
        context.DrawIcon("lock", {right, area.y, MarkSize, MarkSize}, context.ResolveColor("@Accent"));
        right -= MarkSize + 2.0f;
    }
    if (look.alternatives)
        context.DrawIcon("layers", {right, area.y, MarkSize, MarkSize}, context.ResolveColor("@Accent"));
    float badgeY = area.Bottom() - line * 0.8f;
    if (look.preferred)
    {
        DrawBadge(context, {area.x, badgeY}, 68.0f, line * 0.8f, "Preferred");
        badgeY -= line * 0.8f + 2.0f;
    }
    if (look.current)
        DrawBadge(context, {area.x, badgeY}, 56.0f, line * 0.8f, "Current");

    const float textWidth = std::max(0.0f, rect.width - 2.0f * padding);
    float y = area.Bottom();
    context.DrawText(look.line1, {rect.x + padding, y, textWidth, line}, "ui", text, GDEAlignment::Center);
    y += line;
    context.DrawText(look.line2, {rect.x + padding, y, textWidth, line}, "ui", look.line2Warning ? context.ResolveColor("@Warning") : muted, GDEAlignment::Center);
    y += line;
    context.DrawText(look.line3, {rect.x + padding, y, textWidth, line}, "ui", muted, GDEAlignment::Center);
}

} // namespace RetroManager
