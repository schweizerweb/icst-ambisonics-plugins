#include "TimelineComponent.h"
#include "MovementClipEditor.h"
#include "ActionClipEditor.h"
#include "ClipEditorDialogManager.h"
#include "TimelineGroupBinding.h"
#include "AnimatorMath.h"   // isRotationAction, for the undefined-start-chain warning

TimelineComponent::TimelineComponent()
{
    loadIcons(); // Load the SVG icons
    
    horizontalScrollBar = std::make_unique<juce::ScrollBar>(false);
    horizontalScrollBar->addListener(this);
    addAndMakeVisible(horizontalScrollBar.get());
    
    clipEditorManager = std::make_unique<ClipEditorDialogManager>();
    
    setWantsKeyboardFocus(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
}

TimelineComponent::~TimelineComponent()
{
    horizontalScrollBar->removeListener(this);
    
    // Remove as ChangeListener from PointSelection and AmbiSourceSet
    if (pPointSelectionControl != nullptr)
    {
        pPointSelectionControl->removeChangeListener(this);
    }
}

void TimelineComponent::setTimelines(juce::OwnedArray<TimelineModel>* newTimelines)
{
    timelines = newTimelines;
    
    maxDuration = 60000;
    // Find the latest clip end time across all timelines
    if (timelines != nullptr)
    {
        for (int timelineIndex = 0; timelineIndex < timelines->size(); ++timelineIndex)
        {
            auto* timeline = timelines->getUnchecked(timelineIndex);
            if (timeline == nullptr) continue;
            
            // Check movement clips (layer 0)
            for (int clipIndex = 0; clipIndex < timeline->movement.clips.size(); ++clipIndex)
            {
                const auto& clip = timeline->movement.clips.getReference(clipIndex);
                maxDuration = juce::jmax(maxDuration, clip.end());
            }
            
            // Check action clips (layer 1)
            for (int clipIndex = 0; clipIndex < timeline->actions.clips.size(); ++clipIndex)
            {
                const auto& clip = timeline->actions.clips.getReference(clipIndex);
                maxDuration = juce::jmax(maxDuration, clip.end());
            }
        }
    }

    autoResizeBasedOnContent();
    
    repaint();
}

void TimelineComponent::autoResizeBasedOnContent()
{
    const float totalHeight = calculateTotalContentHeight();
    setSize(getWidth(), static_cast<int>(totalHeight));
    
    updateScrollBars();
}

void TimelineComponent::setCurrentTimeline(int index)
{
    if (timelines != nullptr && index >= 0 && index < timelines->size())
    {
        currentTimelineIndex = index;
        
        // Sync to PointSelection
        syncTimelineSelectionToPointSelection();
        
        repaint();
    }
}

void TimelineComponent::setSelectionControl(PointSelection* pPointSelection)
{
    if(pPointSelectionControl != nullptr)
    {
        pPointSelectionControl->removeChangeListener(this);
    }
    
    pPointSelectionControl = pPointSelection;
    
    if (pPointSelectionControl != nullptr)
    {
        pPointSelectionControl->addChangeListener(this);
    }
}

void TimelineComponent::setSourceSet(AmbiSourceSet* pSources)
{
    pSourceSet = pSources;
}

void TimelineComponent::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == pPointSelectionControl && pPointSelectionControl != nullptr)
    {
        // PointSelection changed - sync timeline selection
        syncPointSelectionToTimelineSelection();
    
        // check if group count changed
        int previousGroupCount = timelineValidationStates.size();
        int currentGroupCount = TimelineGroupBinding::slotCount(pSourceSet);
        
        if (currentGroupCount != previousGroupCount)
        {
            syncTimelinesToGroupCount();
        }
    }
}

void TimelineComponent::syncTimelinesToGroupCount()
{
    if (pSourceSet == nullptr) return;
    
    int currentGroupCount = TimelineGroupBinding::slotCount(pSourceSet);
    int currentTimelineCount = timelines != nullptr ? timelines->size() : 0;
    
    // Update validation states array size to match group count
    timelineValidationStates.resize(currentGroupCount);
    
    // If we have more groups than timelines, add new timelines
    if (currentGroupCount > currentTimelineCount && timelines != nullptr)
    {
        for (int i = currentTimelineCount; i < currentGroupCount; ++i)
        {
            timelines->add(new TimelineModel());
        }
    }
    // If we have more timelines than groups, remove empty ones
    else if (currentGroupCount < currentTimelineCount && timelines != nullptr)
    {
        // Remove timelines from the end that have no clips
        for (int i = currentTimelineCount - 1; i >= currentGroupCount; --i)
        {
            bool hasClips = false;
            
            if (auto* timeline = timelines->getUnchecked(i))
            {
                hasClips = (timeline->movement.clips.size() > 0) ||
                          (timeline->actions.clips.size() > 0);
            }
            
            // Only remove if timeline has no clips
            if (!hasClips)
            {
                timelines->remove(i);
                
                // If we're removing the current timeline, update selection
                if (i == currentTimelineIndex)
                {
                    currentTimelineIndex = juce::jmin(currentGroupCount - 1, 0);
                }
                // Adjust current timeline index if needed
                else if (i < currentTimelineIndex)
                {
                    currentTimelineIndex--;
                }
            }
        }
    }
    
    // Update validation states
    updateTimelineValidationStates();
    
    // Validate current selection
    validateTimelineSelection();
    
    autoResizeBasedOnContent();
    
    repaint();
}

void TimelineComponent::updateTimelineValidationStates()
{
    if (timelines == nullptr || pSourceSet == nullptr) return;
    
    int groupCount = TimelineGroupBinding::slotCount(pSourceSet);
    int timelineCount = timelines->size();
    
    // Ensure validation states array is the correct size
    timelineValidationStates.resize(groupCount);
    
    for (int i = 0; i < groupCount; ++i)
    {
        bool isValid = (i < timelineCount);
        bool hasClips = false;
        
        // Check if timeline exists and has clips
        if (isValid)
        {
            auto* timeline = timelines->getUnchecked(i);
            if (timeline != nullptr)
            {
                hasClips = (timeline->movement.clips.size() > 0) ||
                          (timeline->actions.clips.size() > 0);
            }
        }
        
        // Update validation state
        if (i < timelineValidationStates.size())
        {
            timelineValidationStates.getReference(i).isValid = isValid;
            timelineValidationStates.getReference(i).hasClips = hasClips;
        }
    }
}

void TimelineComponent::validateTimelineSelection()
{
    if (pSourceSet == nullptr) return;
    
    int groupCount = TimelineGroupBinding::slotCount(pSourceSet);
    
    // If current selection is beyond group count, change to first timeline
    if (currentTimelineIndex >= groupCount)
    {
        // Check if the invalid timeline has clips
        bool hasClips = false;
        if (currentTimelineIndex < timelines->size())
        {
            auto* timeline = timelines->getUnchecked(currentTimelineIndex);
            if (timeline != nullptr)
            {
                hasClips = (timeline->movement.clips.size() > 0) ||
                          (timeline->actions.clips.size() > 0);
            }
        }
        
        // Only change selection if the timeline doesn't have clips
        // If it has clips, we keep it selected but mark as invalid
        if (!hasClips)
        {
            setCurrentTimeline(juce::jmin(groupCount - 1, 0));
        }
    }
}

void TimelineComponent::setPlayheadPosition(ms_t timeMs)
{
    playheadPosition = timeMs;
    if (playheadPosition > maxDuration)
    {
        // Round up to the next multiple of 10000
        maxDuration = ((playheadPosition + 9999) / 10000) * 10000;
    }
    
    auto visibleTime = visibleEndTime - visibleStartTime;
    if (autoFollow)
    {
        if(playheadPosition > (visibleEndTime - 0.2 * visibleTime))
        {
            visibleStartTime = playheadPosition - (ms_t)(visibleTime * 0.2);
            visibleEndTime = (ms_t)(visibleStartTime + visibleTime);
            updateScrollBars();
        }
        else if(playheadPosition < visibleStartTime)
        {
            visibleStartTime = playheadPosition - (ms_t)(visibleTime * 0.5);
            visibleEndTime = (ms_t)(visibleStartTime + visibleTime);
            updateScrollBars();
        }
    
        setCursorTime(timeMs);
    }
    
    repaint();
}

void TimelineComponent::setAutoFollow(bool shouldAutoFollow)
{
    autoFollow = shouldAutoFollow;
}

void TimelineComponent::setDisplayTimeInSeconds(bool shouldUseSeconds)
{
    if (displayTimeInSeconds == shouldUseSeconds)
        return;

    displayTimeInSeconds = shouldUseSeconds; // renderHeaderToCache() rebuilds the cached ruler bitmap itself, since its tick labels depend on this flag too
    repaint();
}

void TimelineComponent::scrollBarMoved(juce::ScrollBar* scrollBar, double newRangeStart)
{
    if (scrollBar == horizontalScrollBar.get())
    {
        visibleStartTime = static_cast<ms_t>(newRangeStart);
        visibleEndTime = (ms_t)(visibleStartTime + (getWidth() - trackHeaderWidth) / pixelsPerMillisecond);
    }
    
    repaint();
}

juce::Rectangle<float> TimelineComponent::getIconBoundsWithinClip(const Rectangle<float>& clipBounds)
{
    const float iconSize = (clipHeight - 8.0f) * 0.5f;
    const float iconX = clipBounds.getX() + 4.0f;
    const float iconY = clipBounds.getY() + (clipBounds.getHeight() - 2.0f * iconSize) * 0.5f;
    
    return Rectangle<float>(iconX, iconY, iconSize, iconSize);
}

void TimelineComponent::paint(juce::Graphics& g)
{
    // Calculate the content area (excluding scrollbars)
    auto contentArea = getLocalBounds();
    if (horizontalScrollBar->isVisible())
        contentArea.removeFromBottom(horizontalScrollBar->getHeight());
    
    // Only fill the content area, not the scrollbar area
    g.setColour(juce::Colour(0xff2d2d30));
    g.fillRect(contentArea);
    
    if (timelines == nullptr || timelines->size() == 0)
        return;
    
    // Make sure all your timeline painting stays within contentArea
    const auto totalWidth = contentArea.getWidth();
    const auto totalHeight = contentArea.getHeight();
    
    const auto timelineWidth = totalWidth - trackHeaderWidth;
    const auto timelineX = trackHeaderWidth;
    
    // Draw header background
    g.setColour(juce::Colour(0xff252526));
    g.fillRect(timelineX, 0.0f, timelineWidth, headerHeight);
    
    // Draw track headers background
    g.setColour(juce::Colour(0xff333337));
    g.fillRect(0.0f, headerHeight, trackHeaderWidth, totalHeight - headerHeight);
    
    // Draw time markers (using bitmap cache)
    drawHeader(g);
    
    // =========================================================================
    // TIMELINE-BY-TIMELINE PAINTING
    // =========================================================================
    for (int timelineIndex = 0; timelineIndex < timelines->size(); ++timelineIndex)
    {
        auto* timeline = timelines->getUnchecked(timelineIndex);
        if (timeline == nullptr) continue;
        
        const float timelineY = timelineIndexToY(timelineIndex);
        
        // Only draw if this timeline is visible (within viewport)
        if (timelineY + timelineHeaderHeight + timeline->getNumLayers() * trackHeight < 0)
            continue;
        if (timelineY > getHeight())
            continue;
        
        // Check timeline validation state
        bool isValid = true;
        
        if (pSourceSet != nullptr)
        {
            isValid = TimelineGroupBinding::isTimelineBound(pSourceSet, timelineIndex);
        }
        
        const bool isCurrentTimeline = (timelineIndex == currentTimelineIndex);
        
        // Draw timeline header
        juce::Colour headerColour = getTimelineColour(timelineIndex);
        if (!isValid)
        {
            headerColour = headerColour.withMultipliedBrightness(0.3f).withMultipliedSaturation(0.5f);
        }
        
        if (isCurrentTimeline)
        {
            g.setColour(headerColour.withAlpha(isValid ? 0.9f : 0.6f));
            g.fillRect(0.0f, timelineY, (float)totalWidth, timelineHeaderHeight);
            
            if (isValid)
            {
                g.setColour(juce::Colours::white.withAlpha(0.8f));
                g.drawRect(0.0f, timelineY, (float)totalWidth, timelineHeaderHeight, 2.0f);
            }
        }
        else
        {
            g.setColour(headerColour.withAlpha(isValid ? 0.4f : 0.3f));
            g.fillRect(0.0f, timelineY, (float)totalWidth, timelineHeaderHeight);
            
            if (isValid)
            {
                g.setColour(juce::Colours::white.withAlpha(0.2f));
                g.drawRect(0.0f, timelineY, (float)totalWidth, timelineHeaderHeight, 1.0f);
            }
        }
        
        // Draw timeline name
        juce::Colour textColour;
        if (!isValid)
        {
            textColour = juce::Colours::lightgrey.withAlpha(0.5f);
        }
        else if (isCurrentTimeline)
        {
            textColour = juce::Colours::white;
        }
        else
        {
            textColour = juce::Colours::white.withAlpha(0.7f);
        }
        
        g.setColour(textColour);
        g.setFont(juce::FontOptions(isCurrentTimeline ? 16.0f : 14.0f,
                                   isCurrentTimeline ? juce::Font::bold : juce::Font::plain));
        
        juce::String timelineName = "Group " + juce::String(timelineIndex + 1);
        if (!isValid)
        {
            timelineName += " (No Source)";
        }
        
        g.drawText(timelineName,
                   10, (int)(timelineY + 5), (int)(trackHeaderWidth - 20), (int)(timelineHeaderHeight - 10),
                   juce::Justification::centredLeft);
        
        // Draw tracks and clips for this timeline
        for (int layerIndex = 0; layerIndex < timeline->getNumLayers(); ++layerIndex)
        {
            const float trackY = timelineY + timelineHeaderHeight + layerIndexToY(layerIndex);
            
            // Draw track background
            juce::Colour trackColour;
            if (!isValid)
            {
                trackColour = juce::Colour(0xff2a2a2a);
            }
            else if (isCurrentTimeline)
            {
                trackColour = juce::Colour(0xff4a4a4f).withAlpha(0.3f);
            }
            else
            {
                trackColour = juce::Colour(0xff3e3e42).withAlpha(0.6f);
            }
            
            g.setColour(trackColour);
            g.fillRect(timelineX, trackY, timelineWidth, trackHeight);
            
            // Draw track name
            juce::Colour trackTextColour;
            if (!isValid)
            {
                trackTextColour = juce::Colours::lightgrey.withAlpha(0.3f);
            }
            else if (isCurrentTimeline)
            {
                trackTextColour = juce::Colours::white;
            }
            else
            {
                trackTextColour = juce::Colours::white.withAlpha(0.6f);
            }
            
            g.setColour(trackTextColour);
            g.setFont(juce::FontOptions(isCurrentTimeline ? 14.0f : 13.0f,
                                       isCurrentTimeline ? juce::Font::bold : juce::Font::plain));
            
            juce::String trackName = layerIndex == 0 ? "Movement" : "Action";
            g.drawText(trackName,
                       10, (int)(trackY + 5), (int)(trackHeaderWidth - 20), (int)(trackHeight - 10),
                       juce::Justification::centredLeft);
            
            // Draw clips for this track
            bool isMovementClip = (layerIndex == 0);
            int numClips = timeline->getNumClips(layerIndex);

            for (int clipIndex = 0; clipIndex < numClips; ++clipIndex)
            {
                const Clip* clip = nullptr;
                juce::Rectangle<float> bounds;
                if (!getClipAndBounds(timeline, timelineIndex, layerIndex, clipIndex, isMovementClip, clip, bounds))
                    continue;

                {
                    // Check if this clip is selected
                    const bool isSelected = isClipSelected(timelineIndex, layerIndex, clipIndex, isMovementClip);
                    const bool isOverlapping = isClipOverlappingSiblings(timelineIndex, layerIndex, clipIndex);
                    const bool startsUndefined = clipStartsUndefinedChain(timelineIndex, clipIndex, isMovementClip);
                    const bool isMuted = clip->muted;

                    // Clip background with disabled state
                    juce::Colour clipColour = getClipColour(*clip);
                    if (isMuted)
                    {
                        // Desaturated regardless of other states, so muted always reads clearly
                        clipColour = clipColour.withMultipliedSaturation(0.15f).withMultipliedBrightness(0.55f);
                    }
                    if (!isValid)
                    {
                        clipColour = clipColour.withMultipliedBrightness(0.6f).withMultipliedSaturation(0.5f);
                    }
                    else if (isCurrentTimeline)
                    {
                        clipColour = clipColour.withAlpha(isSelected ? 0.9f : 0.8f);
                    }
                    else
                    {
                        clipColour = clipColour.withAlpha(isSelected ? 0.6f : 0.3f);
                    }

                    g.setColour(clipColour);
                    g.fillRoundedRectangle(bounds, clipCornerSize);

                    // Mute indicator: a single diagonal strike across the clip, same metaphor as a
                    // muted track/clip in most DAWs
                    if (isMuted)
                    {
                        g.setColour(juce::Colours::white.withAlpha(isValid ? 0.35f : 0.15f));
                        g.drawLine(bounds.getX(), bounds.getBottom(), bounds.getRight(), bounds.getY(), 1.5f);
                    }

                    // "Starts from wherever the group happens to be" marker: an amber corner wedge,
                    // deliberately quieter than the red overlap warning since this is a caution, not
                    // an error - the clip plays fine, it just won't replay identically.
                    if (startsUndefined && !isOverlapping)
                    {
                        juce::Path wedge;
                        const float w = juce::jmin(9.0f, bounds.getWidth());
                        wedge.startNewSubPath(bounds.getX(), bounds.getY());
                        wedge.lineTo(bounds.getX() + w, bounds.getY());
                        wedge.lineTo(bounds.getX(), bounds.getY() + w);
                        wedge.closeSubPath();

                        g.setColour(juce::Colours::orange.withAlpha(isValid ? 0.85f : 0.35f));
                        g.fillPath(wedge);
                    }

                    // Overlap warning tint, drawn under the border so the border reads crisply on top
                    if (isOverlapping)
                    {
                        g.setColour(juce::Colours::red.withAlpha(isValid ? 0.3f : 0.15f));
                        g.fillRoundedRectangle(bounds, clipCornerSize);
                    }

                    // Clip border - an overlap warning takes priority over the normal selection/validity border
                    if (isOverlapping)
                    {
                        g.setColour(juce::Colours::red.withAlpha(isValid ? 1.0f : 0.5f));
                        g.drawRoundedRectangle(bounds, clipCornerSize, isSelected ? 3.0f : 2.5f);
                    }
                    else if (isSelected)
                    {
                        g.setColour(juce::Colours::white.withAlpha(isValid ? 1.0f : 0.4f));
                        g.drawRoundedRectangle(bounds, clipCornerSize, isCurrentTimeline ? 3.0f : 2.0f);
                    }
                    else if (isValid)
                    {
                        if (isCurrentTimeline)
                        {
                            g.setColour(juce::Colours::white.withAlpha(0.4f));
                            g.drawRoundedRectangle(bounds, clipCornerSize, 1.5f);
                        }
                        else
                        {
                            g.setColour(juce::Colours::white.withAlpha(0.2f));
                            g.drawRoundedRectangle(bounds, clipCornerSize, 1.0f);
                        }
                    }
                    
                    // Clip content (faded for disabled timelines)
                    Rectangle<float> iconBounds = getIconBoundsWithinClip(bounds);
                    updateScaledIcons(iconBounds.getWidth());

                    float iconAlpha = isValid ? (isCurrentTimeline ? 1.0f : 0.5f) : 0.3f;
                    if (isMuted)
                        iconAlpha *= 0.5f;
                    g.setColour(juce::Colours::white.withAlpha(iconAlpha));

                    juce::Drawable* iconDrawable = nullptr;
                    if (isMovementClip && scaledMovementIcon != nullptr)
                    {
                        iconDrawable = scaledMovementIcon.get();
                    }
                    else if (!isMovementClip && scaledActionIcon != nullptr)
                    {
                        iconDrawable = scaledActionIcon.get();
                    }

                    if (iconDrawable != nullptr)
                    {
                        auto transform = juce::AffineTransform::translation(iconBounds.getX(), iconBounds.getY());
                        iconDrawable->draw(g, iconAlpha, transform);
                    }
                    
                    // Draw text only if there's enough space and timeline is not disabled
                    if (isValid && shouldShowClipText(bounds, iconBounds.getWidth()))
                    {
                        const float textX = iconBounds.getRight() + 5.0f;
                        const float availableTextWidth = bounds.getWidth() - (iconBounds.getWidth() + 10.0f);
                        
                        juce::String clipName = getClipDisplayName(timelineIndex, layerIndex, clipIndex, isMovementClip);
                        if (isMuted)
                            clipName = "[Muted] " + clipName;
                        juce::String timeInfo = getClipTimeInfo(*clip);
                        
                        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
                        g.drawText(clipName,
                                   (int)textX, (int)(bounds.getY() + 5.0f), (int)availableTextWidth, 16,
                                   juce::Justification::left);
                        
                        g.setFont(juce::FontOptions(10.0f));
                        g.drawText(timeInfo,
                                   (int)textX, (int)(bounds.getY() + 22.0f), (int)availableTextWidth, 14,
                                   juce::Justification::left);
                    }
                }
            }
            
            // Draw track separator
            juce::Colour separatorColour = juce::Colours::black.withAlpha(isValid ? 0.5f : 0.1f);
            g.setColour(separatorColour);
            g.drawLine(0, (int)(trackY + trackHeight), (int)totalWidth, (int)(trackY + trackHeight), 1.0f);
        }
        
        // Draw timeline separator
        if (timelineIndex < timelines->size() - 1)
        {
            juce::Colour separatorColour = juce::Colours::white.withAlpha(isValid ? 0.3f : 0.1f);
            g.setColour(separatorColour);
            g.drawLine(0, timelineY + timelineHeaderHeight + timeline->getNumLayers() * trackHeight + timelineSpacing / 2,
                      totalWidth, timelineY + timelineHeaderHeight + timeline->getNumLayers() * trackHeight + timelineSpacing / 2, 2.0f);
        }
        
        // =====================================================================
        // Draw diagonal pattern for invalid timelines (after clips)
        // =====================================================================
        if (!isValid)
        {
            // Calculate the full height of this timeline
            float timelineTotalHeight = timelineHeaderHeight;
            for (int layerIndex = 0; layerIndex < timeline->getNumLayers(); ++layerIndex)
            {
                timelineTotalHeight += trackHeight;
            }
            
            // Add spacing if this isn't the last timeline
            if (timelineIndex < timelines->size() - 1)
            {
                timelineTotalHeight += timelineSpacing;
            }
            
            // Draw diagonal pattern over the entire timeline area
            g.setColour(juce::Colour(0xaa800000)); // Dark red with transparency
            
            const float patternSpacing = 8.0f; // Space between diagonal lines
            const float patternWidth = patternSpacing * 4.0f;
            
            // Create a clipping region for this specific timeline
            g.saveState();
            g.reduceClipRegion(juce::Rectangle<int>(0, (int)timelineY, (int)totalWidth, (int)timelineTotalHeight));
            
            // Draw diagonal lines across the entire width
            float startX = -patternWidth; // Start slightly offscreen to ensure full coverage
            while (startX < totalWidth + patternWidth)
            {
                // Draw diagonal line from top-left to bottom-right
                juce::Line<float> diagonalLine(
                    startX, timelineY,
                    startX + patternWidth, timelineY + timelineTotalHeight
                );
                g.drawLine(diagonalLine, 1.5f);
                
                startX += patternSpacing;
            }
            
            g.restoreState();
        }
    }
    
    // =========================================================================
    // GLOBAL ELEMENTS (cursors, playhead, selection rectangle)
    // =========================================================================
    
    // Draw selection rectangle
    if (dragState.isRectangleSelecting && !dragState.selectionRectangle.isEmpty())
    {
        g.setColour(juce::Colours::white.withAlpha(0.3f));
        g.fillRect(dragState.selectionRectangle);
        
        g.setColour(juce::Colours::white);
        g.drawRect(dragState.selectionRectangle, 1.0f);
    }
    
    // Draw placement cursor (fixed, after clicking)
    if (cursorVisible && cursorPosition >= visibleStartTime && cursorPosition <= visibleEndTime)
    {
        const float cursorX = timeToX(cursorPosition);
        g.setColour(juce::Colours::cyan);
        g.drawLine(cursorX, headerHeight, cursorX, totalHeight, 2.0f);
        
        juce::Path cursorHead;
        cursorHead.addTriangle(cursorX - 6, headerHeight,
                              cursorX + 6, headerHeight,
                              cursorX, headerHeight + 12);
        g.fillPath(cursorHead);
    }
    
    // Draw preview cursor (greyish, follows mouse)
    if (!autoFollow && previewCursorVisible && previewCursorPosition >= visibleStartTime && previewCursorPosition <= visibleEndTime)
    {
        const float previewX = timeToX(previewCursorPosition);
        g.setColour(juce::Colours::lightgrey.withAlpha(0.7f));
        g.drawLine(previewX, headerHeight, previewX, totalHeight, 1.0f);
        
        juce::Path previewHead;
        previewHead.addTriangle(previewX - 4, headerHeight,
                               previewX + 4, headerHeight,
                               previewX, headerHeight + 8);
        g.fillPath(previewHead);
    }
    
    // Draw playhead
    if (!autoFollow && playheadPosition >= visibleStartTime && playheadPosition <= visibleEndTime)
    {
        const float playheadX = timeToX(playheadPosition);
        g.setColour(juce::Colours::red);
        g.drawLine(playheadX, headerHeight, playheadX, totalHeight, 2.0f);
    }
}

void TimelineComponent::resized()
{
    const auto totalWidth = getWidth();
    const auto totalHeight = getHeight();
    
    horizontalScrollBar->setBounds(0, totalHeight - scrollBarSize, totalWidth, scrollBarSize);
    
    updateScrollBars();
}

void TimelineComponent::mouseDown(const juce::MouseEvent& event)
{
    // Reset cursor to normal when starting interaction
    setMouseCursor(juce::MouseCursor::NormalCursor);
    
    if (timelines == nullptr || timelines->size() == 0) return;

    const auto pos = event.getPosition();
    
    // Check if we're starting a rectangle selection (Ctrl/Cmd + drag)
    if ((event.mods.isCommandDown() || event.mods.isCtrlDown()) && !event.mods.isShiftDown())
    {
        dragState.isRectangleSelecting = true;
        dragState.dragStartPosition = pos;
        dragState.selectionRectangle.setPosition(pos.x, pos.y);
        dragState.selectionRectangle.setSize(0, 0);
        // Hide preview during drag operations
        hidePreviewCursor();
        return;
    }
    
    // Check if click is on a timeline header
    int clickedTimelineIndex = -1;
    float currentY = headerHeight;
    
    for (int i = 0; i < timelines->size(); ++i)
    {
        if (auto* timeline = timelines->getUnchecked(i))
        {
            float headerBottom = currentY + timelineHeaderHeight;
            
            // Check if click is within this timeline's header area
            if (pos.y >= currentY && pos.y < headerBottom)
            {
                clickedTimelineIndex = i;
                break;
            }
            
            currentY += timelineHeaderHeight + timeline->getNumLayers() * trackHeight + timelineSpacing;
        }
    }
    
    // If header was clicked, check if it's valid before switching
    if (clickedTimelineIndex != -1)
    {
        // Check if timeline is invalid but has clips (disabled)
        bool isValid = false;
        if (pSourceSet != nullptr)
        {
            isValid = TimelineGroupBinding::isTimelineBound(pSourceSet, clickedTimelineIndex);
        }

        // TODO: disable auto follow on click

        if (isValid)
        {
            setCurrentTimeline(clickedTimelineIndex);
            
            // Set cursor at click position in the timeline
            ms_t clickTime = xToTime(static_cast<float>(pos.x));
            setCursorTime(clickTime);
            repaint();
        }
        // If not valid, don't allow selection but still set cursor time
        else
        {
            ms_t clickTime = xToTime(static_cast<float>(pos.x));

            setCursorTime(clickTime);
            repaint();
        }

        return;
    }
    
    // Check if click is on a clip (cycling through any others stacked at the same spot
    // on repeated clicks, so clips hidden behind another one stay reachable)
    auto clipBounds = pickClipAtPositionForClick(pos);

    if (clipBounds.timelineIndex != -1)
    {
        // Check if the timeline containing this clip is disabled
        bool isTimelineDisabled = false;
        if (pSourceSet != nullptr)
        {
            bool isValid = TimelineGroupBinding::isTimelineBound(pSourceSet, clipBounds.timelineIndex);
            bool hasClips = true; // We're clicking on a clip, so it has clips
            
            isTimelineDisabled = !isValid && hasClips;
        }
        
        // Prevent interaction with clips on disabled timelines
        if (isTimelineDisabled)
        {
            // Just set cursor time but don't allow selection or dragging
            ms_t clickTime = xToTime(static_cast<float>(pos.x));
            setCursorTime(clickTime);
            repaint();
            return;
        }
        
        // One undo step per gesture, not per mouse-move. Pending rather than pushed outright, so a
        // plain click that only selects a clip - or a drag that ends where it started - leaves no
        // step behind (see commitPendingIfChanged).
        if (timelines != nullptr)
            undoManager.beginPending(clipBounds.isResizeLeft || clipBounds.isResizeRight
                                         ? "Resize Clip" : "Move Clip",
                                     *timelines);

        // Normal clip interaction for valid timelines
        dragState.isDragging = true;
        dragState.timelineIndex = clipBounds.timelineIndex;
        dragState.layerIndex = clipBounds.layerIndex;
        dragState.clipIndex = clipBounds.clipIndex;
        dragState.isMovementClip = clipBounds.isMovementClip;
        dragState.dragStartPosition = pos;
        
        // Set resize flags directly from the detected bounds
        dragState.isResizingLeft = clipBounds.isResizeLeft;
        dragState.isResizingRight = clipBounds.isResizeRight;
        dragState.isResizing = clipBounds.isResizeLeft || clipBounds.isResizeRight;
        
        // Handle selection based on modifier keys
        bool addToSelection = event.mods.isShiftDown();
        bool toggleSelection = (event.mods.isCommandDown() || event.mods.isCtrlDown()) && !dragState.isResizing;

        if (toggleSelection)
        {
            toggleClipSelection(clipBounds.timelineIndex, clipBounds.layerIndex,
                               clipBounds.clipIndex, clipBounds.isMovementClip);
        }
        else if (addToSelection)
        {
            selectClip(clipBounds.timelineIndex, clipBounds.layerIndex,
                      clipBounds.clipIndex, clipBounds.isMovementClip, true);
        }
        else if (!dragState.isResizing) // Only clear selection if we're not resizing
        {
            // Check if the clicked clip is already selected
            bool clipAlreadySelected = isClipSelected(clipBounds.timelineIndex, clipBounds.layerIndex,
                                                     clipBounds.clipIndex, clipBounds.isMovementClip);
            
            if (!clipAlreadySelected)
            {
                // Single selection - clear others only if this clip isn't already selected
                selectClip(clipBounds.timelineIndex, clipBounds.layerIndex,
                          clipBounds.clipIndex, clipBounds.isMovementClip, false);
            }
            // If clip is already selected, keep the multi-selection and drag all
        }
        
        bool isMovementClip = clipBounds.isMovementClip;
        auto* clip = getClip(clipBounds.timelineIndex, clipBounds.layerIndex,
                            clipBounds.clipIndex, isMovementClip);
        if (clip)
        {
            dragState.dragStartTime = xToTime(static_cast<float>(pos.x));
            dragState.originalStart = clip->start;
            dragState.originalLength = clip->length;
        }
        
        // Switch to clicked timeline (if it's valid)
        if (!isTimelineDisabled)
        {
            setCurrentTimeline(clipBounds.timelineIndex);
        }
        
        repaint();
    }
    else
    {
        // Set fixed cursor at click position and hide preview
        ms_t clickTime = xToTime(static_cast<float>(event.getPosition().x));
        setCursorTime(clickTime);
        
        // Clicked on empty space - clear selection unless shift/ctrl is held
        if (!event.mods.isAnyModifierKeyDown())
        {
            clearSelection();
            repaint();
        }
    }
}

void TimelineComponent::mouseDoubleClick(const juce::MouseEvent& event)
{
    auto clipBounds = findClipAtPosition(event.getPosition());

    if (clipBounds.timelineIndex == -1)
        return;

    // Don't open the editor for clips on disabled (invalid) timelines
    if (pSourceSet != nullptr)
    {
        if (!TimelineGroupBinding::isTimelineBound(pSourceSet, clipBounds.timelineIndex))
            return;
    }

    showClipEditor(clipBounds.timelineIndex, clipBounds.clipIndex, clipBounds.isMovementClip);
}

void TimelineComponent::mouseEnter(const juce::MouseEvent& event)
{
    // Show preview cursor when mouse enters component (if not over clip)
    if (findClipAtPosition(event.getPosition()).timelineIndex == -1)
    {
        updatePreviewCursor(event.getPosition());
    }
}

void TimelineComponent::mouseExit(const juce::MouseEvent& /*event*/)
{
    // Hide preview cursor when mouse leaves component
    hidePreviewCursor();
    setMouseCursor(juce::MouseCursor::NormalCursor);
    
    // Clear status message
    if (statusMessageFunction)
    {
        juce::AttributedString message;
        message.append("Ready",
                      juce::FontOptions(12.0f),
                      juce::Colours::lightgrey);
        statusMessageFunction(message);
    }
}

void TimelineComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (dragState.isRectangleSelecting)
    {
        // Update selection rectangle
        auto currentPos = event.getPosition();
        dragState.selectionRectangle = juce::Rectangle<int>::leftTopRightBottom(
            juce::jmin(dragState.dragStartPosition.x, currentPos.x),
            juce::jmin(dragState.dragStartPosition.y, currentPos.y),
            juce::jmax(dragState.dragStartPosition.x, currentPos.x),
            juce::jmax(dragState.dragStartPosition.y, currentPos.y));
        repaint();
        return;
    }
    
    if (!dragState.isDragging || timelines == nullptr) return;
    
    const auto currentPos = event.getPosition();
        
    // Optionally update cursor during resize operations for visual feedback
    if (dragState.isResizing)
    {
        updatePreviewCursor(currentPos);
    }
    
    const ms_t currentTime = xToTime(static_cast<float>(currentPos.x));
    const ms_t timeDelta = currentTime - dragState.dragStartTime;
    
    // Handle resizing (single clip only)
    if (dragState.isResizing)
    {
        bool isMovementClip = dragState.isMovementClip;
        auto* clip = getClip(dragState.timelineIndex, dragState.layerIndex, dragState.clipIndex, isMovementClip);
        if (!clip) return;
        
        const auto snapTargets = getSnapTargetsForLayer(dragState.timelineIndex, dragState.layerIndex, { dragState.clipIndex });
        const ms_t snapThresholdMs = getSnapThresholdMs();

        if (dragState.isResizingLeft)
        {
            ms_t newStart = juce::jmax<ms_t>(0, dragState.originalStart + timeDelta);
            newStart = snapTimeToTargets(newStart, snapTargets, snapThresholdMs);
            const ms_t newLength = juce::jmax<ms_t>(10, dragState.originalLength - (newStart - dragState.originalStart));

            if (newLength > 10)
            {
                clip->start = newStart;
                clip->length = newLength;
            }
        }
        else if (dragState.isResizingRight)
        {
            const ms_t newEnd = snapTimeToTargets(dragState.originalStart + dragState.originalLength + timeDelta, snapTargets, snapThresholdMs);
            const ms_t newLength = juce::jmax<ms_t>(10, newEnd - dragState.originalStart);
            clip->length = newLength;
        }
    }
    // Handle moving clips (single or multiple)
    else
    {
        // If multiple clips are selected, move all of them
        if (selectedClips.size() > 1)
        {
            // Snap based on the clip actually being dragged, then apply the resulting extra
            // correction uniformly to the whole selection so their relative spacing is preserved.
            ms_t snapCorrection = 0;
            bool isMovementClip = dragState.isMovementClip;
            if (auto* primaryClip = getClip(dragState.timelineIndex, dragState.layerIndex, dragState.clipIndex, isMovementClip))
            {
                juce::Array<int> excluded;
                for (const auto& selected : selectedClips)
                    if (selected.timelineIndex == dragState.timelineIndex && selected.layerIndex == dragState.layerIndex)
                        excluded.add(selected.clipIndex);

                const ms_t candidateStart = juce::jmax<ms_t>(0, primaryClip->start + timeDelta);
                const auto snapTargets = getSnapTargetsForLayer(dragState.timelineIndex, dragState.layerIndex, excluded);
                const ms_t snappedStart = snapClipStart(candidateStart, primaryClip->length, snapTargets, getSnapThresholdMs());
                snapCorrection = snappedStart - candidateStart;
            }

            for (const auto& selected : selectedClips)
            {
                bool selectedIsMovementClip = selected.isMovementClip;
                auto* clip = getClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, selectedIsMovementClip);
                if (clip)
                {
                    clip->start = juce::jmax<ms_t>(0, clip->start + timeDelta + snapCorrection);
                }
            }

            // Update drag start time for next movement
            dragState.dragStartTime = currentTime;
        }
        else
        {
            // Single clip movement
            bool isMovementClip = dragState.isMovementClip;
            auto* clip = getClip(dragState.timelineIndex, dragState.layerIndex, dragState.clipIndex, isMovementClip);
            if (clip)
            {
                const ms_t candidateStart = juce::jmax<ms_t>(0, dragState.originalStart + timeDelta);
                const auto snapTargets = getSnapTargetsForLayer(dragState.timelineIndex, dragState.layerIndex, { dragState.clipIndex });
                clip->start = snapClipStart(candidateStart, clip->length, snapTargets, getSnapThresholdMs());
            }
        }
    }
    
    repaint();
}

void TimelineComponent::mouseUp(const juce::MouseEvent& event)
{
    if (dragState.isRectangleSelecting)
    {
        // Finalize rectangle selection
        bool addToSelection = event.mods.isShiftDown();
        selectClipsInRectangle(dragState.selectionRectangle, addToSelection);
    }
    
    // Commits the gesture started in mouseDown, and only if the clip actually ended up somewhere
    // different - a click-to-select adds nothing to the history.
    if (timelines != nullptr)
        undoManager.commitPendingIfChanged(*timelines);
    else
        undoManager.abandonPending();

    // Reset all drag state
    dragState = DragState();
    
    showPreviewCursor(true);
    
    repaint();
}

void TimelineComponent::mouseMove(const juce::MouseEvent& event)
{
    if (timelines == nullptr || timelines->size() == 0)
    {
        hidePreviewCursor();
        return;
    }
    
    const auto pos = event.getPosition();
    
    // Check if mouse is in the row header section (left side with trackHeaderWidth)
    bool isInRowHeaderSection = pos.x < trackHeaderWidth;
    
    if (isInRowHeaderSection)
    {
        // Mouse is in row header section - hide preview cursor and don't show status messages
        hidePreviewCursor();
        setMouseCursor(juce::MouseCursor::NormalCursor);
        
        // Clear status message when in header area
        if (statusMessageFunction)
        {
            juce::AttributedString message;
            message.append("Ready",
                          juce::FontOptions(12.0f),
                          juce::Colours::lightgrey);
            statusMessageFunction(message);
        }
        return;
    }
    
    // Check if we're over a clip
    auto clipBounds = findClipAtPosition(pos);
    
    if (clipBounds.timelineIndex != -1)
    {
        // Check if timeline is disabled
        bool isTimelineDisabled = false;
        if (pSourceSet != nullptr)
        {
            bool isValid = TimelineGroupBinding::isTimelineBound(pSourceSet, clipBounds.timelineIndex);
            bool hasClips = true; // We're over a clip
            
            isTimelineDisabled = !isValid && hasClips;
        }
        
        // Mouse is over a clip - hide preview cursor and change cursor
        hidePreviewCursor();
        
        if (isTimelineDisabled)
        {
            setMouseCursor(juce::MouseCursor::NormalCursor);
        }
        else if (clipBounds.isResizeLeft || clipBounds.isResizeRight)
        {
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        }
        else
        {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
        }
        
        // Send clip information to status bar
        if (statusMessageFunction)
        {
            juce::AttributedString message;
            
            // Clip name in bold
            message.append(clipBounds.displayName,
                          juce::FontOptions(12.0f, juce::Font::bold),
                          getClipColourFromTimeline(clipBounds.timelineIndex));
            
            // Time info
            message.append(" - " + clipBounds.timeInfo,
                          juce::FontOptions(12.0f),
                          juce::Colours::lightgrey);
            
            if (isTimelineDisabled)
            {
                message.append(" (Timeline Invalid - No Interaction)",
                              juce::FontOptions(11.0f),
                              juce::Colours::red);
            }
            else if (clipBounds.isResizeLeft)
            {
                message.append(" (Drag left edge to resize)",
                              juce::FontOptions(11.0f),
                              juce::Colours::yellow);
            }
            else if (clipBounds.isResizeRight)
            {
                message.append(" (Drag right edge to resize)",
                              juce::FontOptions(11.0f),
                              juce::Colours::yellow);
            }
            else
            {
                message.append(" (Drag to move)",
                              juce::FontOptions(11.0f),
                              juce::Colours::lightblue);
            }
            
            statusMessageFunction(message);
        }
    }
    else
    {
        // Mouse is not over a clip - show preview cursor and time position
        setMouseCursor(juce::MouseCursor::NormalCursor);
        updatePreviewCursor(pos);
        
        // Send time position to status bar
        if (statusMessageFunction)
        {
            ms_t currentTime = xToTime(static_cast<float>(pos.x));
            
            juce::AttributedString message;
            message.append("Position: ",
                          juce::FontOptions(12.0f),
                          juce::Colours::lightgrey);
            
            message.append(formatTimeValueWithUnit(currentTime, displayTimeInSeconds),
                          juce::FontOptions(12.0f, juce::Font::bold),
                          juce::Colours::white);
            
            statusMessageFunction(message);
        }
    }
}

void TimelineComponent::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (event.mods.isAltDown())
    {
        zoom(wheel.deltaY > 0 ? 1.05f : (1.0f/1.05f));
    }
    else
    {
        horizontalScrollBar->mouseWheelMove(event, wheel);
    }
    
    if(!approximatelyEqual(wheel.deltaY, 0.0f) && !event.mods.isAnyModifierKeyDown())
    {
        // Vertical scrolling - forward to parent viewport
        if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
        {
            viewport->mouseWheelMove(event.getEventRelativeTo(viewport), wheel);
        }
    }
}

void TimelineComponent::timelineSelectionChanged()
{
//    currentTimelineIndex = timelineSelector->getSelectedId() - 1;
    
    // Sync to PointSelection
    syncTimelineSelectionToPointSelection();
        
    repaint();
}

bool TimelineComponent::keyPressed(const juce::KeyPress& key)
{
    // Nudge selected clips left/right with arrow keys
    if (selectedClips.size() > 0)
    {
        ms_t nudgeAmount = 0;
        bool isNudge = false;
        
        // Determine nudge amount based on modifier keys
        if (key.getModifiers().isShiftDown())
        {
            // Shift + arrow = large nudge (1 second)
            nudgeAmount = NUDGE_LARGE_MS;
        }
        else if (key.getModifiers().isAltDown() || key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown())
        {
            // Alt/Cmd/Ctrl + arrow = medium nudge (100ms)
            nudgeAmount = NUDGE_MEDIUM_MS;
        }
        else
        {
            // Arrow only = small nudge (10ms)
            nudgeAmount = NUDGE_SMALL_MS;
        }
        
        // Apply nudge based on arrow key direction
        if (key.getKeyCode() == juce::KeyPress::leftKey)
        {
            nudgeSelectedClips(-nudgeAmount);
            isNudge = true;
        }
        else if (key.getKeyCode() == juce::KeyPress::rightKey)
        {
            nudgeSelectedClips(nudgeAmount);
            isNudge = true;
        }
        
        if (isNudge)
        {
            repaint();
            return true;
        }
    }
    
    // Handle keys without modifiers
    // Handle keys without modifiers using if-else (not switch)
    const int keyCode = key.getKeyCode();
    
    if (keyCode == juce::KeyPress::escapeKey)
    {
        clearSelection();
        repaint();
        return true;
    }

    if (keyCode == 'M' && selectedClips.size() > 0)
    {
        toggleMuteSelectedClips();
        repaint();
        return true;
    }

    return false;
}

void TimelineComponent::toggleMuteSelectedClips()
{
    if (!selectedClips.isEmpty())
        pushUndoStep(selectedClips.size() > 1 ? "Mute Clips" : "Mute Clip");

    if (selectedClips.isEmpty())
        return;

    // If any selected clip is currently unmuted, mute the whole selection; otherwise unmute it -
    // avoids a confusing per-clip toggle that leaves a mixed mute state after one keypress.
    bool anyUnmuted = false;
    for (const auto& selected : selectedClips)
    {
        bool isMovementClip = selected.isMovementClip;
        if (auto* clip = getClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, isMovementClip))
            if (!clip->muted)
                anyUnmuted = true;
    }

    for (const auto& selected : selectedClips)
    {
        bool isMovementClip = selected.isMovementClip;
        if (auto* clip = getClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, isMovementClip))
            clip->muted = anyUnmuted;
    }
}

void TimelineComponent::nudgeSelectedClips(ms_t nudgeAmount)
{
    if (!selectedClips.isEmpty())
        pushUndoStep("Nudge Clips");

    if (selectedClips.isEmpty() || nudgeAmount == 0)
        return;
    
    // Nudge all selected clips
    for (const auto& selected : selectedClips)
    {
        bool isMovementClip = selected.isMovementClip;
        auto* clip = getClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, isMovementClip);
        if (clip)
        {
            ms_t newStart = clip->start + nudgeAmount;
            
            // Ensure clip doesn't go below 0
            if (newStart < 0)
                newStart = 0;
            
            clip->start = newStart;
        }
    }
}

float TimelineComponent::timeToX(ms_t time) const
{
    return trackHeaderWidth + (time - visibleStartTime) * pixelsPerMillisecond;
}

ms_t TimelineComponent::xToTime(float x) const
{
    return visibleStartTime + static_cast<ms_t>((x - trackHeaderWidth) / pixelsPerMillisecond);
}

float TimelineComponent::layerIndexToY(int layerIndex) const
{
    return layerIndex * trackHeight;
}

int TimelineComponent::yToLayerIndex(float y) const
{
    return static_cast<int>(y / trackHeight);
}

float TimelineComponent::timelineIndexToY(int timelineIndex) const
{
    if (timelines == nullptr) return headerHeight;
    
    float y = headerHeight;
    for (int i = 0; i < timelineIndex; ++i)
    {
        if (auto* timeline = timelines->getUnchecked(i))
        {
            y += timelineHeaderHeight + timeline->getNumLayers() * trackHeight + timelineSpacing;
        }
    }
    return y;
}

int TimelineComponent::yToTimelineIndex(float y) const
{
    if (timelines == nullptr) return -1;
    
    float currentY = headerHeight;
    for (int i = 0; i < timelines->size(); ++i)
    {
        if (auto* timeline = timelines->getUnchecked(i))
        {
            float timelineHeight = timelineHeaderHeight + timeline->getNumLayers() * trackHeight + timelineSpacing;
            if (y >= currentY && y < currentY + timelineHeight)
                return i;
            currentY += timelineHeight;
        }
    }
    return -1;
}

void TimelineComponent::updateScrollBars()
{
    if (timelines == nullptr || timelines->size() == 0)
    {
        horizontalScrollBar->setVisible(false);
        return;
    }
    
    // HORIZONTAL SCROLLBAR (keep your existing logic)
    for (int i = 0; i < timelines->size(); ++i)
    {
        if (auto* timeline = timelines->getUnchecked(i))
        {
            ms_t latestTime = 0;
            for (int layerIdx = 0; layerIdx < timeline->getNumLayers(); ++layerIdx)
            {
                for (int clipIdx = 0; clipIdx < timeline->getNumClips(layerIdx); ++clipIdx)
                {
                    bool isMovementClip = false;
                    if (auto* clip = getClip(i, layerIdx, clipIdx, isMovementClip))
                    {
                        latestTime = juce::jmax(latestTime, clip->end());
                    }
                }
            }
            maxDuration = juce::jmax(maxDuration, latestTime + 5000);
        }
    }
    
    float visibleWidthMs = (getWidth() - trackHeaderWidth) / pixelsPerMillisecond;
    bool needsHorizontalScroll = maxDuration > visibleWidthMs;
    horizontalScrollBar->setVisible(needsHorizontalScroll);
    
    if (needsHorizontalScroll)
    {
        horizontalScrollBar->setRangeLimits(0, maxDuration);
        horizontalScrollBar->setCurrentRange(visibleStartTime, visibleWidthMs);
        horizontalScrollBar->setSingleStepSize((visibleEndTime - visibleStartTime)*0.01);
    }
}

juce::String TimelineComponent::generateClipFullInfo(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip, const Clip& clip) const
{
    juce::String info;
    
    // Basic information
    info << "Group " << (timelineIndex + 1) << " - ";
    info << (layerIndex == 0 ? "Movement" : "Action") << " Clip\n";
    info << "Name: " << (clip.id.isNotEmpty() ? clip.id : "Unnamed") << "\n";
    if (clip.muted)
        info << "Muted\n";

    // Time information
    info << "Start: " << formatTimeValueWithUnit(clip.start, displayTimeInSeconds) << "\n";
    info << "End: " << formatTimeValueWithUnit(clip.end(), displayTimeInSeconds) << "\n";
    info << "Duration: " << formatTimeValueWithUnit(clip.length, displayTimeInSeconds) << "\n";
    
    // Additional clip-specific information
    if (isMovementClip)
    {
        const auto& movementClip = static_cast<const MovementClip&>(clip);
        info << "Type: " << movementTypeToString(movementClip.movementType) << "\n";
        info << (movementClip.useStartPoint ? "Defined start position" : "Inherits its start position") << "\n";

        if (movementTypeUsesWaypoints(movementClip.movementType))
            info << "Waypoints: " << movementClip.waypoints.size() << "\n";
    }
    else
    {
        const auto& actionClip = static_cast<const ActionClip&>(clip);
        info << "Actions: " << actionClip.actions.size() << "\n";
    }
    

    // Matches the amber corner wedge drawn on this clip exactly - the marker on its own tells you
    // something is worth knowing, this says what.
    if (clipStartsUndefinedChain(timelineIndex, clipIndex, isMovementClip))
    {
        info << "\n! First clip to use this - it starts from whatever state the group happens to be\n";
        info << "  in, so the timeline will not replay identically. Define a start value to pin it.\n";
    }
    return info;
}

// Selection methods implementation
void TimelineComponent::selectClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip, bool addToSelection)
{
    if (!addToSelection)
    {
        selectedClips.clear();
    }
    
    SelectedClip newClip;
    newClip.timelineIndex = timelineIndex;
    newClip.layerIndex = layerIndex;
    newClip.clipIndex = clipIndex;
    newClip.isMovementClip = isMovementClip;
    
    // Check if not already selected
    if (!isClipSelected(timelineIndex, layerIndex, clipIndex, isMovementClip))
    {
        selectedClips.add(newClip);
    }
}

void TimelineComponent::deselectClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip)
{
    for (int i = selectedClips.size() - 1; i >= 0; --i)
    {
        if (selectedClips.getReference(i).equals(timelineIndex, layerIndex, clipIndex, isMovementClip))
        {
            selectedClips.remove(i);
            break;
        }
    }
}

void TimelineComponent::toggleClipSelection(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip)
{
    if (isClipSelected(timelineIndex, layerIndex, clipIndex, isMovementClip))
    {
        deselectClip(timelineIndex, layerIndex, clipIndex, isMovementClip);
    }
    else
    {
        selectClip(timelineIndex, layerIndex, clipIndex, isMovementClip, true);
    }
}

bool TimelineComponent::getClipAndBounds(const TimelineModel* timeline, int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip,
                                         const Clip*& outClip, juce::Rectangle<float>& outBounds) const
{
    const Clip* clip = isMovementClip ?
        static_cast<const Clip*>(&timeline->movement.clips.getReference(clipIndex)) :
        static_cast<const Clip*>(&timeline->actions.clips.getReference(clipIndex));

    if (!clip) return false;

    // Check if clip is visible in the current time range
    if (clip->end() < visibleStartTime || clip->start > visibleEndTime)
        return false;

    // Calculate the visible portion of the clip
    ms_t visibleClipStart = juce::jmax(clip->start, visibleStartTime);
    ms_t visibleClipEnd = juce::jmin(clip->end(), visibleEndTime);
    ms_t visibleClipLength = visibleClipEnd - visibleClipStart;

    if (visibleClipLength <= 0) return false;

    const float timelineY = timelineIndexToY(timelineIndex);
    const float trackY = timelineY + timelineHeaderHeight + layerIndexToY(layerIndex);
    const float x = timeToX(visibleClipStart);
    const float width = visibleClipLength * pixelsPerMillisecond;
    const float clipY = trackY + (trackHeight - clipHeight) * 0.5f;

    juce::Rectangle<float> bounds(x, clipY, juce::jmax(10.0f, width), clipHeight);

    // Only report if clip is vertically visible
    if (bounds.getBottom() < 0 || bounds.getY() > getHeight())
        return false;

    outClip = clip;
    outBounds = bounds;
    return true;
}

// Does this action clip actually drive the given quantity (rotation, or stretch)?
static bool actionClipUses(const ActionClip& clip, bool rotation)
{
    for (const auto& action : clip.actions)
    {
        if (action.getTiming() == TimingType::None)
            continue;

        if (rotation ? AnimatorMath::isRotationAction(action.getAction())
                     : (action.getAction() == ActionType::Stretch))
            return true;
    }

    return false;
}

// ...and does it drive it without saying where to start from?
static bool actionClipLacksStart(const ActionClip& clip, bool rotation)
{
    for (const auto& action : clip.actions)
    {
        if (action.getTiming() == TimingType::None)
            continue;

        const bool matches = rotation ? AnimatorMath::isRotationAction(action.getAction())
                                      : (action.getAction() == ActionType::Stretch);

        if (matches && !action.getUseStartValue())
            return true;
    }

    return false;
}

bool TimelineComponent::clipStartsUndefinedChain(int timelineIndex, int clipIndex, bool isMovementClip) const
{
    auto* timeline = getTimelineModel(timelineIndex);
    if (timeline == nullptr) return false;

    if (isMovementClip)
    {
        if (clipIndex < 0 || clipIndex >= timeline->movement.clips.size()) return false;

        const auto& clip = timeline->movement.clips.getReference(clipIndex);
        if (clip.useStartPoint)
            return false;

        // Only the earliest movement clip starts the chain.
        for (int i = 0; i < timeline->movement.clips.size(); ++i)
            if (i != clipIndex && timeline->movement.clips.getReference(i).start < clip.start)
                return false;

        return true;
    }

    if (clipIndex < 0 || clipIndex >= timeline->actions.clips.size()) return false;

    const auto& clip = timeline->actions.clips.getReference(clipIndex);

    // Rotation and Stretch are independent chains - a clip can pin one and inherit the other.
    for (const bool rotation : { true, false })
    {
        if (!actionClipLacksStart(clip, rotation))
            continue;

        bool anEarlierClipAlreadyUsesIt = false;

        for (int i = 0; i < timeline->actions.clips.size() && !anEarlierClipAlreadyUsesIt; ++i)
        {
            if (i == clipIndex) continue;

            const auto& other = timeline->actions.clips.getReference(i);
            anEarlierClipAlreadyUsesIt = (other.start < clip.start) && actionClipUses(other, rotation);
        }

        if (!anEarlierClipAlreadyUsesIt)
            return true;
    }

    return false;
}

bool TimelineComponent::isClipOverlappingSiblings(int timelineIndex, int layerIndex, int clipIndex) const
{
    if (timelines == nullptr || timelineIndex < 0 || timelineIndex >= timelines->size())
        return false;

    auto* timeline = (*timelines)[timelineIndex];
    if (timeline == nullptr) return false;

    const Clip* clip = timeline->getClip(layerIndex, clipIndex);
    if (clip == nullptr) return false;

    const int numClips = timeline->getNumClips(layerIndex);
    for (int i = 0; i < numClips; ++i)
    {
        if (i == clipIndex) continue;

        const Clip* other = timeline->getClip(layerIndex, i);
        if (other == nullptr) continue;

        if (clip->start < other->end() && other->start < clip->end())
            return true;
    }

    return false;
}

juce::Array<ms_t> TimelineComponent::getSnapTargetsForLayer(int timelineIndex, int layerIndex, const juce::Array<int>& excludeClipIndices) const
{
    juce::Array<ms_t> targets;

    if (timelines == nullptr || timelineIndex < 0 || timelineIndex >= timelines->size())
        return targets;

    auto* timeline = (*timelines)[timelineIndex];
    if (timeline == nullptr) return targets;

    const int numClips = timeline->getNumClips(layerIndex);
    for (int i = 0; i < numClips; ++i)
    {
        if (excludeClipIndices.contains(i)) continue;

        if (const Clip* other = timeline->getClip(layerIndex, i))
        {
            targets.add(other->start);
            targets.add(other->end());
        }
    }

    return targets;
}

ms_t TimelineComponent::getSnapThresholdMs() const
{
    return pixelsPerMillisecond > 0.0f
        ? juce::jmax<ms_t>(1, static_cast<ms_t>(snapThresholdPixels / pixelsPerMillisecond))
        : 0;
}

ms_t TimelineComponent::snapTimeToTargets(ms_t candidateTime, const juce::Array<ms_t>& targets, ms_t thresholdMs) const
{
    ms_t best = candidateTime;
    ms_t bestDist = thresholdMs + 1;

    for (auto t : targets)
    {
        const ms_t dist = std::abs(static_cast<int64_t>(t - candidateTime));
        if (dist <= thresholdMs && dist < bestDist)
        {
            bestDist = dist;
            best = t;
        }
    }

    return best;
}

ms_t TimelineComponent::snapClipStart(ms_t candidateStart, ms_t length, const juce::Array<ms_t>& targets, ms_t thresholdMs) const
{
    ms_t bestStart = candidateStart;
    ms_t bestDist = thresholdMs + 1;
    const ms_t candidateEnd = candidateStart + length;

    for (auto t : targets)
    {
        // Snap the clip's left edge onto this target.
        const ms_t distStart = std::abs(static_cast<int64_t>(t - candidateStart));
        if (distStart <= thresholdMs && distStart < bestDist)
        {
            bestDist = distStart;
            bestStart = t;
        }

        // Snap the clip's right edge onto this target.
        const ms_t distEnd = std::abs(static_cast<int64_t>(t - candidateEnd));
        if (distEnd <= thresholdMs && distEnd < bestDist)
        {
            bestDist = distEnd;
            bestStart = t - length;
        }
    }

    return bestStart;
}

juce::Array<TimelineComponent::ClipBounds> TimelineComponent::findAllClipsAtPosition(const juce::Point<int>& position) const
{
    juce::Array<ClipBounds> clipsAtPos;

    if (timelines == nullptr) return clipsAtPos;

    // Iterate back-to-front (matching paint(), which draws later indices on top), so the
    // results come out ordered topmost-first. This keeps hit-testing consistent with what's
    // actually visible: the clip you see on top is the one findAllClipsAtPosition[0] returns.
    for (int timelineIndex = timelines->size() - 1; timelineIndex >= 0; --timelineIndex)
    {
        auto* timeline = timelines->getUnchecked(timelineIndex);
        if (timeline == nullptr) continue;

        for (int layerIndex = timeline->getNumLayers() - 1; layerIndex >= 0; --layerIndex)
        {
            bool isMovementClip = (layerIndex == 0);
            int numClips = timeline->getNumClips(layerIndex);

            for (int clipIndex = numClips - 1; clipIndex >= 0; --clipIndex)
            {
                const Clip* clip = nullptr;
                juce::Rectangle<float> bounds;
                if (!getClipAndBounds(timeline, timelineIndex, layerIndex, clipIndex, isMovementClip, clip, bounds))
                    continue;

                if (!bounds.contains(position.toFloat()))
                    continue;

                ClipBounds clipBounds;
                clipBounds.timelineIndex = timelineIndex;
                clipBounds.layerIndex = layerIndex;
                clipBounds.clipIndex = clipIndex;
                clipBounds.isMovementClip = isMovementClip;
                clipBounds.bounds = bounds;

                // Populate clip information
                clipBounds.displayName = getClipDisplayName(timelineIndex, layerIndex, clipIndex, isMovementClip);
                clipBounds.timeInfo = getClipTimeInfo(*clip);

                // Check resize handles (only for current timeline and selected clips)
                if (timelineIndex == currentTimelineIndex &&
                    isClipSelected(timelineIndex, layerIndex, clipIndex, isMovementClip))
                {
                    const auto posX = static_cast<float>(position.x);

                    if (posX >= bounds.getX() && posX <= bounds.getX() + resizeHandleWidth)
                        clipBounds.isResizeLeft = true;
                    else if (posX >= bounds.getRight() - resizeHandleWidth && posX <= bounds.getRight())
                        clipBounds.isResizeRight = true;
                }

                clipsAtPos.add(clipBounds);
            }
        }
    }

    return clipsAtPos;
}

void TimelineComponent::clearSelection()
{
    selectedClips.clear();
}

bool TimelineComponent::isClipSelected(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip) const
{
    for (const auto& selected : selectedClips)
    {
        if (selected.equals(timelineIndex, layerIndex, clipIndex, isMovementClip))
        {
            return true;
        }
    }
    return false;
}

void TimelineComponent::selectClipsInRectangle(const juce::Rectangle<int>& rect, bool addToSelection)
{
    if (!addToSelection)
    {
        clearSelection();
    }
    
    if (timelines == nullptr) return;

    for (int timelineIndex = 0; timelineIndex < timelines->size(); ++timelineIndex)
    {
        auto* timeline = timelines->getUnchecked(timelineIndex);
        if (timeline == nullptr) continue;

        for (int layerIndex = 0; layerIndex < timeline->getNumLayers(); ++layerIndex)
        {
            bool isMovementClip = (layerIndex == 0);
            int numClips = timeline->getNumClips(layerIndex);

            for (int clipIndex = 0; clipIndex < numClips; ++clipIndex)
            {
                const Clip* clip = nullptr;
                juce::Rectangle<float> bounds;
                if (!getClipAndBounds(timeline, timelineIndex, layerIndex, clipIndex, isMovementClip, clip, bounds))
                    continue;

                if (rect.intersects(bounds.toNearestInt()))
                {
                    selectClip(timelineIndex, layerIndex, clipIndex, isMovementClip, true);
                }
            }
        }
    }
}

TimelineComponent::ClipBounds TimelineComponent::findClipAtPosition(const juce::Point<int>& position)
{
    // findAllClipsAtPosition returns candidates topmost-first, so the first one is
    // exactly the clip that's actually visible (and thus clickable) at this position.
    auto candidates = findAllClipsAtPosition(position);
    return candidates.isEmpty() ? ClipBounds() : candidates.getReference(0);
}

TimelineComponent::ClipBounds TimelineComponent::pickClipAtPositionForClick(const juce::Point<int>& position)
{
    auto candidates = findAllClipsAtPosition(position);

    if (candidates.isEmpty())
    {
        clickCyclePosition = { -1, -1 };
        clickCycleIndex = 0;
        return ClipBounds();
    }

    // Repeated clicks at (roughly) the same spot step to the next clip underneath;
    // a click anywhere else starts back at the topmost one.
    constexpr int clickCycleTolerancePx = 3;
    const bool sameSpotAsLastClick = std::abs(position.x - clickCyclePosition.x) <= clickCycleTolerancePx
                                   && std::abs(position.y - clickCyclePosition.y) <= clickCycleTolerancePx;

    clickCycleIndex = sameSpotAsLastClick ? (clickCycleIndex + 1) % candidates.size() : 0;
    clickCyclePosition = position;

    return candidates.getReference(clickCycleIndex);
}

juce::Colour TimelineComponent::getClipColour(const Clip& clip) const
{
    return clip.colour;
}

juce::String TimelineComponent::getClipDisplayName(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip) const
{
    if (timelines == nullptr) return "Clip";
    
    bool tempIsMovementClip = isMovementClip;
    const auto* clip = getClip(timelineIndex, layerIndex, clipIndex, tempIsMovementClip);
    if (!clip) return "Clip";
    
    if (clip->id.isNotEmpty())
        return clip->id;
    
    return isMovementClip ? "Movement" : "Action";
}

juce::String TimelineComponent::getClipTimeInfo(const Clip& clip) const
{
    return formatTimeValue(clip.start, displayTimeInSeconds) + " - " + formatTimeValueWithUnit(clip.end(), displayTimeInSeconds);
}

juce::Colour TimelineComponent::getTimelineColour(int timelineIndex) const
{
    const juce::Colour colours[] = {
        juce::Colours::cornflowerblue,
        juce::Colours::mediumseagreen,
        juce::Colours::coral,
        juce::Colours::goldenrod,
        juce::Colours::plum,
        juce::Colours::lightsteelblue
    };
    
    return colours[timelineIndex % juce::numElementsInArray(colours)];
}

const Clip* TimelineComponent::getClip(int timelineIndex, int layerIndex, int clipIndex, bool& isMovementClip) const
{
    if (timelines == nullptr || timelineIndex < 0 || timelineIndex >= timelines->size())
        return nullptr;
    
    auto* timeline = timelines->getUnchecked(timelineIndex);
    if (timeline == nullptr) return nullptr;
    
    if (layerIndex == 0)
    {
        isMovementClip = true;
        if (clipIndex >= 0 && clipIndex < timeline->movement.clips.size())
            return static_cast<const Clip*>(&timeline->movement.clips.getReference(clipIndex));
    }
    else if (layerIndex == 1)
    {
        isMovementClip = false;
        if (clipIndex >= 0 && clipIndex < timeline->actions.clips.size())
            return static_cast<const Clip*>(&timeline->actions.clips.getReference(clipIndex));
    }
    
    return nullptr;
}

Clip* TimelineComponent::getClip(int timelineIndex, int layerIndex, int clipIndex, bool& isMovementClip)
{
    return const_cast<Clip*>(static_cast<const TimelineComponent*>(this)->getClip(timelineIndex, layerIndex, clipIndex, isMovementClip));
}

bool TimelineComponent::removeClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip)
{
    if (timelines == nullptr || timelineIndex < 0 || timelineIndex >= timelines->size())
        return false;
    
    auto* timeline = timelines->getUnchecked(timelineIndex);
    if (timeline == nullptr) return false;
    
    clipEditorManager->closeAllWindows();
    
    bool success = false;
    
    if (isMovementClip && layerIndex == 0)
    {
        if (clipIndex >= 0 && clipIndex < timeline->movement.clips.size())
        {
            timeline->movement.clips.remove(clipIndex);
            success = true;
        }
    }
    else if (!isMovementClip && layerIndex == 1)
    {
        if (clipIndex >= 0 && clipIndex < timeline->actions.clips.size())
        {
            timeline->actions.clips.remove(clipIndex);
            success = true;
        }
    }
    
    // Remove from selection if it was selected
    if (success)
    {
        deselectClip(timelineIndex, layerIndex, clipIndex, isMovementClip);
    }
    
    return success;
}

TimelineModel* TimelineComponent::getCurrentTimeline() const
{
    if (timelines == nullptr || currentTimelineIndex < 0 || currentTimelineIndex >= timelines->size())
        return nullptr;
    
    return timelines->getUnchecked(currentTimelineIndex);
}

// In TimelineComponent.cpp
void TimelineComponent::loadIcons()
{
    // Load movement icon from embedded SVG
    if (BinaryData::movement_icon_svg != nullptr && BinaryData::movement_icon_svgSize > 0)
    {
        movementIcon = juce::Drawable::createFromImageData(BinaryData::movement_icon_svg, BinaryData::movement_icon_svgSize);
        if (movementIcon != nullptr)
        {
            movementIcon->replaceColour(juce::Colours::black, juce::Colours::white);
        }
    }
    
    // Load action icon from embedded SVG
    if (BinaryData::action_icon_svg != nullptr && BinaryData::action_icon_svgSize > 0)
    {
        actionIcon = juce::Drawable::createFromImageData(BinaryData::action_icon_svg, BinaryData::action_icon_svgSize);
        if (actionIcon != nullptr)
        {
            actionIcon->replaceColour(juce::Colours::black, juce::Colours::white);
        }
    }
}

void TimelineComponent::updateScaledIcons(float iconSize)
{
    if (approximatelyEqual(lastIconSize, iconSize)) return; // Already scaled to this size
    
    lastIconSize = iconSize;
    
    // Scale movement icon
    if (movementIcon != nullptr)
    {
        scaledMovementIcon = movementIcon->createCopy();
        scaledMovementIcon->setTransformToFit(juce::Rectangle<float>(0, 0, iconSize, iconSize),
                                            juce::RectanglePlacement::centred);
    }
    
    // Scale action icon
    if (actionIcon != nullptr)
    {
        scaledActionIcon = actionIcon->createCopy();
        scaledActionIcon->setTransformToFit(juce::Rectangle<float>(0, 0, iconSize, iconSize),
                                          juce::RectanglePlacement::centred);
    }
}

int TimelineComponent::calculateTotalContentHeight() const
{
    if (timelines == nullptr || timelines->size() == 0)
        return static_cast<int>(headerHeight);
    
    float totalHeight = headerHeight;
    for (int i = 0; i < timelines->size(); ++i)
    {
        if (auto* timeline = timelines->getUnchecked(i))
        {
            totalHeight += timelineHeaderHeight + timeline->getNumLayers() * trackHeight + timelineSpacing;
        }
    }
    
    // Subtract the last timeline spacing
    if (timelines->size() > 0)
        totalHeight -= timelineSpacing;
    
    if(horizontalScrollBar->isVisible())
    {
        totalHeight += ( scrollBarSize + 4 );
    }
    
    return static_cast<int>(totalHeight);
}

void TimelineComponent::renderHeaderToCache()
{
    const int headerAreaHeight = static_cast<int>(headerHeight);
    
    // Check if cache is still valid
    if (headerCache &&
        cachedHeaderVisibleStartTime == visibleStartTime &&
        cachedHeaderVisibleEndTime == visibleEndTime &&
        approximatelyEqual(cachedHeaderPixelsPerMillisecond, pixelsPerMillisecond) &&
        cachedHeaderWidth == getWidth() &&
        cachedHeaderHeight == headerAreaHeight &&
        cachedHeaderDisplayTimeInSeconds == displayTimeInSeconds)
    {
        return; // Cache is still valid
    }

    // Update cache dimensions
    cachedHeaderVisibleStartTime = visibleStartTime;
    cachedHeaderVisibleEndTime = visibleEndTime;
    cachedHeaderPixelsPerMillisecond = pixelsPerMillisecond;
    cachedHeaderWidth = getWidth();
    cachedHeaderHeight = headerAreaHeight;
    cachedHeaderDisplayTimeInSeconds = displayTimeInSeconds;
    
    // Create or update the cache image
    if (!headerCache || headerCache->getWidth() != cachedHeaderWidth || headerCache->getHeight() != cachedHeaderHeight)
    {
        headerCache = std::make_unique<juce::Image>(juce::Image::ARGB, cachedHeaderWidth, cachedHeaderHeight, true);
    }
    
    // Clear the cache with header background color
    juce::Graphics g(*headerCache);
    g.fillAll(juce::Colour(0xff252526)); // Header background color
    
    const float totalWidth = static_cast<float>(cachedHeaderWidth);
    const float timelineX = trackHeaderWidth;
    
    // Calculate visible duration
    const float visibleDuration = visibleEndTime - visibleStartTime;
    
    // Determine if we should use milliseconds or seconds
    const bool useMilliseconds = visibleDuration < 2000; // Switch to ms when full span < 2s
    
    // Calculate optimal time step to get approximately 7-8 labels
    const float targetNumberOfLabels = 7.5f; // Increased for more labels
    float baseTimeStep = visibleDuration / targetNumberOfLabels;
    
    // Round to a nice human-readable time step
    ms_t timeStep;
    if (useMilliseconds) {
        // Millisecond steps for short durations
        if (baseTimeStep <= 50) {
            timeStep = 50; // 50ms steps
        } else if (baseTimeStep <= 100) {
            timeStep = 100; // 100ms steps
        } else if (baseTimeStep <= 200) {
            timeStep = 200; // 200ms steps
        } else if (baseTimeStep <= 250) {
            timeStep = 250; // 250ms steps
        } else if (baseTimeStep <= 500) {
            timeStep = 500; // 500ms steps
        } else {
            timeStep = 1000; // 1 second steps
        }
    } else {
        // Second steps for longer durations
        if (baseTimeStep <= 500) {
            timeStep = 500; // 0.5 second steps
        } else if (baseTimeStep <= 1000) {
            timeStep = 1000; // 1 second steps
        } else if (baseTimeStep <= 2000) {
            timeStep = 2000; // 2 second steps
        } else if (baseTimeStep <= 5000) {
            timeStep = 5000; // 5 second steps
        } else if (baseTimeStep <= 10000) {
            timeStep = 10000; // 10 second steps
        } else {
            timeStep = 15000; // 15 second steps (instead of 30s)
        }
    }
    
    // Draw minor ticks in header (smaller marks between the main marks)
    ms_t minorTimeStep = timeStep / (useMilliseconds ? 2 : 4);
    ms_t currentMinorTime = (visibleStartTime / minorTimeStep) * minorTimeStep;
    
    g.setColour(juce::Colours::lightgrey.withAlpha(0.2f));
    while (currentMinorTime <= visibleEndTime) {
        // Skip positions that would have major ticks
        if (currentMinorTime % timeStep != 0) {
            const float x = timeToX(currentMinorTime);
            if (x >= timelineX && x <= totalWidth) {
                // Draw minor tick in header only (shorter line)
                g.drawVerticalLine(static_cast<int>(x), headerHeight - 8, headerHeight);
            }
        }
        currentMinorTime += minorTimeStep;
    }
    
    // Draw major ticks with labels
    ms_t currentTime = (visibleStartTime / timeStep) * timeStep;
    
    g.setColour(juce::Colours::lightgrey.withAlpha(0.3f));
    g.setFont(juce::FontOptions(12.0f));
    
    while (currentTime <= visibleEndTime) {
        const float x = timeToX(currentTime);
        if (x >= timelineX && x <= totalWidth) {
            // Draw major tick line in header only
            g.drawVerticalLine(static_cast<int>(x), 0, headerHeight);
            
            // Format time text - the unit shown here always follows the user's display
            // preference; useMilliseconds (above) only governs the tick step granularity,
            // which stays zoom-driven regardless of which unit is being displayed.
            juce::String timeText = formatTimeValueWithUnit(currentTime, displayTimeInSeconds);

            // Draw time text
            g.setColour(juce::Colours::lightgrey);
            g.drawText(timeText,
                      static_cast<int>(x) + 2, 2, 60, (int)(headerHeight - 4),
                      juce::Justification::left);
        }
        currentTime += timeStep;
    }
}

void TimelineComponent::drawHeader(juce::Graphics& g)
{
    // Update cache if needed
    renderHeaderToCache();
    
    // Draw the cached header
    if (headerCache)
    {
        g.drawImageAt(*headerCache, 0, 0);
    }
    
    // Draw major lines through entire timeline (always painted fresh)
    const float totalWidth = static_cast<float>(getWidth());
    const float totalHeight = static_cast<float>(getHeight());
    const float timelineX = trackHeaderWidth;
    
    // Calculate visible duration
    const float visibleDuration = visibleEndTime - visibleStartTime;
    
    // Use the same logic as header cache to determine time step
    const bool useMilliseconds = visibleDuration < 2000;
    const float targetNumberOfLabels = 7.5f; // Match the cache
    float baseTimeStep = visibleDuration / targetNumberOfLabels;
    
    // Round to the same human-readable time step
    ms_t timeStep;
    if (useMilliseconds) {
        if (baseTimeStep <= 50) {
            timeStep = 50;
        } else if (baseTimeStep <= 100) {
            timeStep = 100;
        } else if (baseTimeStep <= 200) {
            timeStep = 200;
        } else if (baseTimeStep <= 250) {
            timeStep = 250;
        } else if (baseTimeStep <= 500) {
            timeStep = 500;
        } else {
            timeStep = 1000;
        }
    } else {
        if (baseTimeStep <= 500) {
            timeStep = 500;
        } else if (baseTimeStep <= 1000) {
            timeStep = 1000;
        } else if (baseTimeStep <= 2000) {
            timeStep = 2000;
        } else if (baseTimeStep <= 5000) {
            timeStep = 5000;
        } else if (baseTimeStep <= 10000) {
            timeStep = 10000;
        } else {
            timeStep = 15000;
        }
    }
    
    // Draw major lines through entire timeline
    g.setColour(juce::Colours::lightgrey.withAlpha(0.3f));
    ms_t currentTime = (visibleStartTime / timeStep) * timeStep;
    
    while (currentTime <= visibleEndTime) {
        const float x = timeToX(currentTime);
        if (x >= timelineX && x <= totalWidth) {
            // Draw major line through entire height (below header)
            g.drawVerticalLine(static_cast<int>(x), headerHeight, totalHeight);
        }
        currentTime += timeStep;
    }
}

void TimelineComponent::setCursorPosition(ms_t time)
{
    cursorPosition = juce::jmax<ms_t>(0, time);
    repaint();
}

void TimelineComponent::showCursor(bool shouldShow)
{
    if (cursorVisible != shouldShow)
    {
        cursorVisible = shouldShow;
        repaint();
    }
}

void TimelineComponent::setPreviewCursorPosition(ms_t time)
{
    previewCursorPosition = juce::jmax<ms_t>(0, time);
    repaint();
}

void TimelineComponent::showPreviewCursor(bool shouldShow)
{
    if (previewCursorVisible != shouldShow)
    {
        previewCursorVisible = shouldShow;
        repaint();
    }
}

void TimelineComponent::setCursorTime(ms_t time)
{
    setCursorPosition(time);
    showCursor(true);
    // Hide preview when setting fixed cursor
    showPreviewCursor(false);
}

ms_t TimelineComponent::getCursorTime() const
{
    return cursorPosition;
}

void TimelineComponent::updatePreviewCursor(const juce::Point<int>& mousePos)
{
    ms_t time = xToTime(static_cast<float>(mousePos.x));
    setPreviewCursorPosition(time);
    showPreviewCursor(true);
}

void TimelineComponent::hidePreviewCursor()
{
    showPreviewCursor(false);
}


bool TimelineComponent::shouldShowClipText(const juce::Rectangle<float>& clipBounds, float iconSize) const
{
    const float minWidthForText = iconSize * 2.5f; // 2.5x icon size as threshold
    return clipBounds.getWidth() >= minWidthForText;
}

bool TimelineComponent::duplicateClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip)
{
    if (timelines == nullptr || timelineIndex < 0 || timelineIndex >= timelines->size())
        return false;
    
    auto* timeline = timelines->getUnchecked(timelineIndex);
    if (timeline == nullptr) return false;
    
    bool success = false;
    
    if (isMovementClip && layerIndex == 0)
    {
        if (clipIndex >= 0 && clipIndex < timeline->movement.clips.size())
        {
            const auto& originalClip = timeline->movement.clips.getReference(clipIndex);
            
            // Create a duplicate clip
            MovementClip newClip = originalClip;
            
            // Place at cursor position if available, otherwise after original
            if (cursorVisible)
            {
                newClip.start = cursorPosition;
            }
            else
            {
                newClip.start = originalClip.start + originalClip.length + 100; // 100ms gap after original
            }
            
            newClip.id = generateDuplicateClipId(originalClip.id);
            
            timeline->movement.clips.add(newClip);
            success = true;
            
            // Select the new duplicated clip
            selectClip(timelineIndex, layerIndex, timeline->movement.clips.size() - 1, true, false);
        }
    }
    else if (!isMovementClip && layerIndex == 1)
    {
        if (clipIndex >= 0 && clipIndex < timeline->actions.clips.size())
        {
            const auto& originalClip = timeline->actions.clips.getReference(clipIndex);
            
            // Create a duplicate clip
            ActionClip newClip = originalClip;
            
            // Place at cursor position if available, otherwise after original
            if (cursorVisible)
            {
                newClip.start = cursorPosition;
            }
            else
            {
                newClip.start = originalClip.start + originalClip.length + 100; // 100ms gap after original
            }
            
            newClip.id = generateDuplicateClipId(originalClip.id);
            
            timeline->actions.clips.add(newClip);
            success = true;
            
            // Select the new duplicated clip
            selectClip(timelineIndex, layerIndex, timeline->actions.clips.size() - 1, false, false);
        }
    }
    
    if (success)
    {
        // Update max duration if needed
        if (auto* clip = getClip(timelineIndex, layerIndex,
                                isMovementClip ? timeline->movement.clips.size() - 1 : timeline->actions.clips.size() - 1,
                                isMovementClip))
        {
            maxDuration = juce::jmax(maxDuration, clip->end() + 5000);
        }
        
        repaint();
    }
    
    return success;
}

juce::String TimelineComponent::generateDuplicateClipId(const juce::String& originalId)
{
    if (originalId.isEmpty())
        return "Copy";
    
    // Check if the ID already ends with "Copy" or "Copy (n)"
    if (originalId.endsWith("Copy"))
    {
        // Check for pattern "Copy (n)"
        int openParen = originalId.lastIndexOfChar('(');
        int closeParen = originalId.lastIndexOfChar(')');
        
        if (openParen != -1 && closeParen != -1 && closeParen > openParen + 1)
        {
            juce::String numberStr = originalId.substring(openParen + 1, closeParen);
            int copyNumber = numberStr.getIntValue();
            
            if (copyNumber > 0)
            {
                // Increment the copy number
                juce::String baseName = originalId.substring(0, openParen - 1); // Remove " (n)"
                return baseName + " (" + juce::String(copyNumber + 1) + ")";
            }
        }
        
        // Just "Copy" -> make it "Copy 2"
        return originalId + " 2";
    }
    
    // Add "Copy" to the original ID
    return originalId + " Copy";
}

void TimelineComponent::showClipEditor(int timelineIndex, int clipIndex, bool isMovementClip)
{
    if (isMovementClip)
    {
        clipEditorManager->showMovementEditor(this, timelineIndex, clipIndex);
    }
    else
    {
        clipEditorManager->showActionEditor(this, timelineIndex, clipIndex);
    }
}

AmbiSourceSet* TimelineComponent::getSources() const
{
    return pSourceSet;
}

PointSelection* TimelineComponent::getPointSelection() const
{
    return pPointSelectionControl;
}

TimelineModel* TimelineComponent::getTimelineModel(int timelineIndex) const
{
    if (timelines == nullptr || timelineIndex < 0 || timelineIndex >= timelines->size())
        return nullptr;
    
    return timelines->getUnchecked(timelineIndex);
}

void TimelineComponent::syncTimelineSelectionToPointSelection()
{
    if (pPointSelectionControl == nullptr) return;
    
    // When timeline selection changes, update PointSelection
    if (timelines != nullptr && currentTimelineIndex >= 0 && currentTimelineIndex < timelines->size())
    {
        // Select the group corresponding to the current timeline
        // Assuming timeline index maps directly to group index
        pPointSelectionControl->selectGroup(currentTimelineIndex, false);
    }
    else
    {
        // No timeline selected, clear group selection
        pPointSelectionControl->unselectPoint();
    }
}

void TimelineComponent::syncPointSelectionToTimelineSelection()
{
    if (pPointSelectionControl == nullptr) return;
    
    // When PointSelection changes, update timeline selection
    if (pPointSelectionControl->getSelectionMode() == PointSelection::Group)
    {
        Array<int> selectedGroups = pPointSelectionControl->getSelectedIndices();
        if (!selectedGroups.isEmpty())
        {
            // Use the first selected group as the current timeline
            int groupIndex = selectedGroups.getFirst();
            if (groupIndex >= 0 && groupIndex < getNumTimelines())
            {
                setCurrentTimeline(groupIndex);
            }
        }
    }
}

void TimelineComponent::setStatusMessageFunction(std::function<void(const juce::AttributedString&)> function)
{
    statusMessageFunction = function;
}

juce::Colour TimelineComponent::getClipColourFromTimeline(int timelineIndex) const
{
    // Use the same colors as timeline headers for consistency
    return getTimelineColour(timelineIndex).brighter(0.3f);
}

void TimelineComponent::pushUndoStep(const juce::String& name)
{
    if (timelines != nullptr)
        undoManager.pushStep(name, *timelines);
}

void TimelineComponent::refreshAfterUndoRedo()
{
    // Every clip editor is addressed by (timeline, clip) index into an array that has just been
    // replaced wholesale, so any open one may now point at a different clip or past the end.
    if (clipEditorManager != nullptr)
        clipEditorManager->closeAllWindows();

    // Same reasoning for the selection, which is a list of those same indices.
    selectedClips.clear();
    dragState = DragState();
    undoManager.abandonPending();

    // The restored state may hold fewer timelines than before.
    if (timelines != nullptr)
        currentTimelineIndex = juce::jlimit(0, juce::jmax(0, timelines->size() - 1), currentTimelineIndex);

    autoResizeBasedOnContent();
    updateScrollBars();
    repaint();
}

void TimelineComponent::deleteSelectedClips()
{
    if (selectedClips.isEmpty())
        return;

    pushUndoStep(selectedClips.size() > 1 ? "Delete Clips" : "Delete Clip");

    // Delete all selected clips
    for (int i = selectedClips.size() - 1; i >= 0; --i)
    {
        const auto& selected = selectedClips.getReference(i);
        removeClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, selected.isMovementClip);
    }
    
    selectedClips.clear();
    repaint();
}

void TimelineComponent::cutSelectedClips()
{
    if (selectedClips.isEmpty())
        return;

    pushUndoStep(selectedClips.size() > 1 ? "Cut Clips" : "Cut Clip");

    copySelectedClips();
    
    // Delete all selected clips after copying
    for (int i = selectedClips.size() - 1; i >= 0; --i)
    {
        const auto& selected = selectedClips.getReference(i);
        removeClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, selected.isMovementClip);
    }
    selectedClips.clear();
    
    repaint();
}

void TimelineComponent::copySelectedClips()
{
    // Clear previous clipboard data
    clipboard.clear();
    
    if (selectedClips.isEmpty())
        return;
    
    // Create a temporary timeline to store only the selected clips
    auto* timelineCopy = new TimelineModel();
    
    // Copy selected clips
    for (const auto& selected : selectedClips)
    {
        bool isMovementClip = selected.isMovementClip;
        auto* originalClip = getClip(selected.timelineIndex, selected.layerIndex, selected.clipIndex, isMovementClip);
        if (!originalClip) continue;
        
        if (isMovementClip)
        {
            MovementClip newClip = *static_cast<const MovementClip*>(originalClip);
            timelineCopy->movement.clips.add(newClip);
        }
        else
        {
            ActionClip newClip = *static_cast<const ActionClip*>(originalClip);
            timelineCopy->actions.clips.add(newClip);
        }
    }
    
    clipboard.timelineData.add(timelineCopy);
    clipboard.hasData = true;
}

void TimelineComponent::pasteClips()
{
    if (clipboard.hasData)
        pushUndoStep("Paste Clips");

    if (!clipboard.hasData || clipboard.timelineData.isEmpty())
        return;

    if (auto* currentTimeline = getCurrentTimeline())
    {
        if (auto* sourceTimeline = clipboard.timelineData.getFirst())
        {
            clearSelection();
            insertClipsIntoTimeline(getCurrentTimelineIndex(), currentTimeline, *sourceTimeline, getCursorTime(), true);
            repaint();
        }
    }
}

void TimelineComponent::insertTimelineAtCursor(int targetTimelineIndex, const TimelineModel& source)
{
    pushUndoStep("Insert Clips");

    if (timelines == nullptr || targetTimelineIndex < 0 || targetTimelineIndex >= timelines->size())
        return;

    if (auto* targetTimeline = timelines->getUnchecked(targetTimelineIndex))
    {
        insertClipsIntoTimeline(targetTimelineIndex, targetTimeline, source, getCursorTime(), false);
        repaint();
    }
}

void TimelineComponent::insertClipsIntoTimeline(int targetTimelineIndex, TimelineModel* targetTimeline, const TimelineModel& source,
                                                ms_t timeOffset, bool selectInserted)
{
    // Find the earliest clip time in the source to maintain relative timing
    ms_t earliestTime = std::numeric_limits<ms_t>::max();
    for (const auto& clip : source.movement.clips)
        earliestTime = juce::jmin(earliestTime, clip.start);
    for (const auto& clip : source.actions.clips)
        earliestTime = juce::jmin(earliestTime, clip.start);

    if (earliestTime == std::numeric_limits<ms_t>::max())
        earliestTime = 0;

    for (const auto& clip : source.movement.clips)
    {
        MovementClip newClip = clip;
        newClip.start = timeOffset + (clip.start - earliestTime);
        newClip.id = generateUniqueClipId(targetTimeline->movement.clips, clip.id);

        int newClipIndex = targetTimeline->movement.clips.size();
        targetTimeline->movement.clips.add(newClip);

        if (selectInserted)
            selectClip(targetTimelineIndex, 0, newClipIndex, true, true);
    }

    for (const auto& clip : source.actions.clips)
    {
        ActionClip newClip = clip;
        newClip.start = timeOffset + (clip.start - earliestTime);
        newClip.id = generateUniqueClipId(targetTimeline->actions.clips, clip.id);

        int newClipIndex = targetTimeline->actions.clips.size();
        targetTimeline->actions.clips.add(newClip);

        if (selectInserted)
            selectClip(targetTimelineIndex, 1, newClipIndex, false, true);
    }
}

void TimelineComponent::duplicateSelectedClips()
{
    if (!selectedClips.isEmpty())
        pushUndoStep(selectedClips.size() > 1 ? "Duplicate Clips" : "Duplicate Clip");

    if (!selectedClips.isEmpty())
    {
        // Store current selection since it will change during duplication
        auto currentSelection = selectedClips;
        
        // Clear selection first
        clearSelection();
        
        // Duplicate all selected clips
        for (const auto& selected : currentSelection)
        {
            duplicateClip(selected.timelineIndex, selected.layerIndex,
                         selected.clipIndex, selected.isMovementClip);
        }
        
        repaint();
    }
}

void TimelineComponent::addMovementClip()
{
    pushUndoStep("Add Movement Clip");

    if (auto* currentTimeline = getCurrentTimeline())
    {
        MovementClip newClip;
        newClip.id = "Movement " + juce::String(currentTimeline->movement.clips.size() + 1);
        newClip.start = getCursorTime();
        newClip.length = 1000; // 1 second default
        newClip.colour = juce::Colours::cornflowerblue;
        
        currentTimeline->movement.clips.add(newClip);
        repaint();
    }
}

void TimelineComponent::addActionClip()
{
    pushUndoStep("Add Action Clip");

    if (auto* currentTimeline = getCurrentTimeline())
    {
        ActionClip newClip;
        newClip.id = "Action " + juce::String(currentTimeline->actions.clips.size() + 1);
        newClip.start = getCursorTime();
        newClip.length = 1000; // 1 second default
        newClip.colour = juce::Colours::orange;
        
        currentTimeline->actions.clips.add(newClip);
        repaint();
    }
}

void TimelineComponent::selectAllClips()
{
    clearSelection();
    
    if (auto* currentTimeline = getCurrentTimeline())
    {
        // Add movement clips
        for (int i = 0; i < currentTimeline->movement.clips.size(); ++i)
        {
            selectClip(getCurrentTimelineIndex(), 0, i, true, true);
        }
        
        // Add action clips
        for (int i = 0; i < currentTimeline->actions.clips.size(); ++i)
        {
            selectClip(getCurrentTimelineIndex(), 1, i, false, true);
        }
        
        repaint();
    }
}

void TimelineComponent::deselectAllClips()
{
    clearSelection();
    repaint();
}

juce::String TimelineComponent::generateUniqueClipId(const juce::Array<MovementClip>& existingClips, const juce::String& baseId)
{
    juce::Array<juce::String> existingIds;
    for (const auto& clip : existingClips)
        existingIds.add(clip.id);

    return makeUniqueClipId(existingIds, baseId, "Movement Clip");
}

juce::String TimelineComponent::generateUniqueClipId(const juce::Array<ActionClip>& existingClips, const juce::String& baseId)
{
    juce::Array<juce::String> existingIds;
    for (const auto& clip : existingClips)
        existingIds.add(clip.id);

    return makeUniqueClipId(existingIds, baseId, "Action Clip");
}

juce::String TimelineComponent::makeUniqueClipId(const juce::Array<juce::String>& existingIds, const juce::String& baseId, const juce::String& defaultLabel)
{
    if (baseId.isEmpty())
        return defaultLabel;

    juce::String newId = baseId;
    int copyNumber = 1;

    // Check if this ID already exists
    bool idExists = false;
    do {
        idExists = false;
        for (const auto& id : existingIds)
        {
            if (id == newId)
            {
                idExists = true;
                newId = baseId + " (" + juce::String(copyNumber++) + ")";
                break;
            }
        }
    } while (idExists);

    return newId;
}
