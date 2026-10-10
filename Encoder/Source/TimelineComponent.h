#pragma once

#include "JuceHeader.h"
#include "TimelineModel.h"
#include "AnimatorUndoManager.h"
#include "TimelineTypes.h"
#include "../../Common/PointSelection.h"
#include "../../Common/AmbiSourceSet.h"
#include <cmath>

class ClipEditorDialogManager;
class ZoomSettings;

class TimelineComponent : public juce::Component,
                          public juce::ScrollBar::Listener,
                          public juce::ChangeListener
{
public:
    TimelineComponent();
    ~TimelineComponent() override;

    void setTimelines(juce::OwnedArray<TimelineModel>* timelines);
    void setSelectionControl(PointSelection* pPointSelection);
    void setSourceSet(AmbiSourceSet* pSources);
    // The main radar's zoom, used by the clip previews' real-world view when the project has no
    // finite distance scaler to borrow a world size from.
    void setZoomSettings(ZoomSettings* pZoom) { pZoomSettings = pZoom; }
    ZoomSettings* getZoomSettings() const { return pZoomSettings; }
    void setStatusMessageFunction(std::function<void(const juce::AttributedString&)> function);
    void setPlayheadPosition(ms_t timeMs);
    void setAutoFollow(bool shouldAutoFollow);
    void setDisplayTimeInSeconds(bool shouldUseSeconds);
    bool isDisplayTimeInSeconds() const { return displayTimeInSeconds; }
    void autoResizeBasedOnContent();
    void setCurrentTimeline(int index);
    int getCurrentTimelineIndex() const { return currentTimelineIndex; }
    int getNumTimelines() const { return timelines != nullptr ? timelines->size() : 0; }

    // ScrollBar::Listener
    void scrollBarMoved(juce::ScrollBar* scrollBar, double newRangeStart) override;
    
    int calculateTotalContentHeight() const;
    
    // Component
    void paint(juce::Graphics& g) override;
    void resized() override;
    
    // MouseListener
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDoubleClick(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    // Keyboard
    bool keyPressed(const juce::KeyPress& key) override;
    void nudgeSelectedClips(ms_t nudgeAmount);
    void toggleMuteSelectedClips();
    
    // ChangeListener method
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    
    ms_t getPlayheadPosition() const { return playheadPosition; }
    ms_t maxDuration = 60000;
    
    // zoom
    static constexpr float ZOOM_RESET = 0.0f;
    static constexpr float ZOOM_MAX = 10.0f; // pixel per ms
    
    void zoom(float zoomFactor)
    {
        if(approximatelyEqual(zoomFactor, ZOOM_RESET))
        {
            pixelsPerMillisecond = DEFAULT_PIXELS_PER_MS;
        }
        else
        {
            float zoomMin = getWidth() / maxDuration;
            pixelsPerMillisecond = juce::jlimit(zoomMin, ZOOM_MAX, pixelsPerMillisecond * zoomFactor);
        }
        
        updateScrollBars();
        repaint();
    }
    
    AmbiSourceSet* getSources() const;
    PointSelection* getPointSelection() const;
    TimelineModel* getTimelineModel(int timelineIndex) const;
    TimelineModel* getCurrentTimeline() const;
    const juce::Array<SelectedClip>& getSelectedClips() const { return selectedClips; }
    
    // Selection methods
    void selectClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip, bool addToSelection = false);
    void deselectClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip);
    void toggleClipSelection(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip);
    bool isClipSelected(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip) const;
    void selectClipsInRectangle(const juce::Rectangle<int>& rect, bool addToSelection = false);
    void clearSelection();
    
    // Clip access helpers
    const Clip* getClip(int timelineIndex, int layerIndex, int clipIndex, bool& isMovementClip) const;
    Clip* getClip(int timelineIndex, int layerIndex, int clipIndex, bool& isMovementClip);
    bool removeClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip);
    bool duplicateClip(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip);
    void showClipEditor(int timelineIndex, int clipIndex, bool isMovementClip);
    
    // Cursor control methods
    void setCursorTime(ms_t time);
    ms_t getCursorTime() const;
    bool isCursorSet() const { return cursorVisible; }
    void updatePreviewCursor(const juce::Point<int>& mousePos);
    void hidePreviewCursor();
    
    // Selection state queries for menu enabling
    bool hasSelectedClips() const { return !selectedClips.isEmpty(); }
    bool hasClipboardData() const { return clipboard.hasData; }

    // Public methods for manipulations
    void deleteSelectedClips();
    void cutSelectedClips();
    void copySelectedClips();
    void pasteClips();

    // Merges a source timeline's clips into an existing target timeline, offsetting clip
    // start times so the earliest clip lands on the current cursor position (like pasteClips,
    // but for an arbitrary target timeline rather than the current one/clipboard).
    void insertTimelineAtCursor(int targetTimelineIndex, const TimelineModel& source);

    void duplicateSelectedClips();
    void selectAllClips();
    void deselectAllClips();
    void addMovementClip();
    void addActionClip();

    // ---- Undo/redo ----
    // The history lives here because this is where almost every clip mutation happens; the animator
    // window reaches it for the Edit menu, and the clip editors use it for their Apply.
    AnimatorUndoManager& getUndoManager() { return undoManager; }

    // Snapshots the CURRENT state as the point undo returns to. Call before mutating.
    void pushUndoStep(const juce::String& name);

    // Puts the UI back in a consistent state after the timelines array has been replaced wholesale.
    void refreshAfterUndoRedo();
    
private:
    struct ClipBounds
    {
        int timelineIndex = -1;
        int layerIndex = -1;
        int clipIndex = -1;
        bool isMovementClip = false;
        juce::Rectangle<float> bounds;
        bool isResizeLeft = false;
        bool isResizeRight = false;
        
        // Clip information for tooltips
        juce::String displayName;
        juce::String timeInfo;
        juce::String fullInfo;
    
        // For selection comparison
        bool equals(int t, int l, int c, bool m) const {
            return timelineIndex == t && layerIndex == l && clipIndex == c && isMovementClip == m;
        }
    };

    struct DragState
    {
        bool isDragging = false;
        bool isResizing = false;
        bool isResizingLeft = false;
        bool isResizingRight = false;
        bool isRectangleSelecting = false;
        int timelineIndex = -1;
        int layerIndex = -1;
        int clipIndex = -1;
        bool isMovementClip = false;
        ms_t dragStartTime = 0;
        ms_t originalStart = 0;
        ms_t originalLength = 0;
        juce::Point<int> dragStartPosition;
        juce::Rectangle<int> selectionRectangle;
    };

    ZoomSettings* pZoomSettings = nullptr;
    juce::OwnedArray<TimelineModel>* timelines = nullptr;
    int currentTimelineIndex = 0;
    
    std::unique_ptr<juce::ScrollBar> horizontalScrollBar;
    
    ms_t playheadPosition = 0;
    bool autoFollow = true;
    bool displayTimeInSeconds = true;
    
    // Selection state
    juce::Array<SelectedClip> selectedClips;
    DragState dragState;
    AnimatorUndoManager undoManager;

    // Click-cycling state, for stepping through a stack of overlapping clips (see pickClipAtPositionForClick)
    juce::Point<int> clickCyclePosition { -1, -1 };
    int clickCycleIndex = 0;
    
    // Coordinate conversion methods
    float timeToX(ms_t time) const;
    ms_t xToTime(float x) const;
    float layerIndexToY(int layerIndex) const;
    int yToLayerIndex(float y) const;
    float timelineIndexToY(int timelineIndex) const;
    int yToTimelineIndex(float y) const;
    
    // Layout constants
    float headerHeight = 30.0f;
    float trackHeaderWidth = 150.0f;
    float trackHeight = 50.0f;
    float timelineSpacing = 20.0f;
    float timelineHeaderHeight = 20.0f;
    float clipHeight = 40.0f;
    float clipCornerSize = 4.0f;
    float resizeHandleWidth = 6.0f;
    float snapThresholdPixels = 8.0f; // screen-space, so the snap "feel" stays constant across zoom levels
    const int scrollBarSize = 16;
    
    // constants for nudge amounts
    static constexpr ms_t NUDGE_SMALL_MS = 10;    // 10ms nudge
    static constexpr ms_t NUDGE_MEDIUM_MS = 100;  // 100ms nudge
    static constexpr ms_t NUDGE_LARGE_MS = 1000;  // 1 second nudge
    static constexpr float DEFAULT_PIXELS_PER_MS = 0.1f;
    
    // View state
    ms_t visibleStartTime = 0;
    ms_t visibleEndTime = 10000;
    float pixelsPerMillisecond = DEFAULT_PIXELS_PER_MS;
   
    // Update methods
    void updateScrollBars();
    void repositionScrollBars();
    ClipBounds findClipAtPosition(const juce::Point<int>& position);
    juce::Array<ClipBounds> findAllClipsAtPosition(const juce::Point<int>& position) const;

    // Like findClipAtPosition, but repeated clicks at (approximately) the same spot step
    // through overlapping clips one at a time instead of always returning the topmost one.
    // Used for click-driven clip selection only (not hover/double-click).
    ClipBounds pickClipAtPositionForClick(const juce::Point<int>& position);

    // Computes the on-screen bounds of a single clip, accounting for the current visible time range.
    // Returns false if the clip doesn't exist or isn't currently visible (in which case outClip/outBounds are untouched).
    bool getClipAndBounds(const TimelineModel* timeline, int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip,
                          const Clip*& outClip, juce::Rectangle<float>& outBounds) const;
    void timelineSelectionChanged();
    
    // Rendering helpers
    juce::Colour getClipColour(const Clip& clip) const;
    juce::String getClipDisplayName(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip) const;
    juce::String getClipTimeInfo(const Clip& clip) const;
    juce::Colour getTimelineColour(int timelineIndex) const;
    juce::Rectangle<float> getIconBoundsWithinClip(const juce::Rectangle<float>& clipBounds);

    // True if this clip's time range overlaps another clip in the same timeline/layer - same rule
    // as AnimatorMainView::validateTimelines(), but scoped to a single clip so it can be drawn as a
    // clear visual warning rather than only surfaced as a status bar message.
    bool isClipOverlappingSiblings(int timelineIndex, int layerIndex, int clipIndex) const;

    // True when this clip begins a chain whose outcome depends on whatever state the group happened
    // to be in, so the timeline does not replay identically.
    //
    // Only the FIRST clip to use a given quantity is flagged. A later clip without a start value
    // inherits deterministically from the one before it, so marking those too would be noise - it is
    // the head of the chain that has nothing defined to start from.
    //
    // Deliberately a warning and not a restriction: "move from wherever we are to a defined
    // position" is a perfectly reasonable thing to want.
    bool clipStartsUndefinedChain(int timelineIndex, int clipIndex, bool isMovementClip) const;

    // Snapping support, so clips can easily be placed exactly touching (not overlapping) without
    // pixel-perfect dragging. Collects the start/end times of every clip in the given layer except
    // the ones being dragged (excludeClipIndices), to snap against.
    juce::Array<ms_t> getSnapTargetsForLayer(int timelineIndex, int layerIndex, const juce::Array<int>& excludeClipIndices) const;
    ms_t getSnapThresholdMs() const;

    // Returns candidateStart unchanged, unless either edge of a clip of the given length starting
    // there lands within the snap threshold of one of the targets - in which case that edge is
    // snapped exactly onto the target.
    ms_t snapClipStart(ms_t candidateStart, ms_t length, const juce::Array<ms_t>& targets, ms_t thresholdMs) const;

    // Returns candidateTime unchanged unless it lands within the snap threshold of one of the
    // targets, in which case it's snapped exactly onto the nearest one. Used when only one edge of
    // the clip (e.g. a resize handle) is moving.
    ms_t snapTimeToTargets(ms_t candidateTime, const juce::Array<ms_t>& targets, ms_t thresholdMs) const;
    
    std::unique_ptr<juce::Drawable> movementIcon;
    std::unique_ptr<juce::Drawable> actionIcon;
    std::unique_ptr<juce::Drawable> scaledMovementIcon;
    std::unique_ptr<juce::Drawable> scaledActionIcon;
    float lastIconSize = 0.0f;
    
    void updateScaledIcons(float iconSize);
    void loadIcons();
    
    // Bitmap cache for header time markers
    std::unique_ptr<juce::Image> headerCache;
    ms_t cachedHeaderVisibleStartTime = 0;
    ms_t cachedHeaderVisibleEndTime = 0;
    float cachedHeaderPixelsPerMillisecond = 0.0f;
    int cachedHeaderWidth = 0;
    int cachedHeaderHeight = 0;
    bool cachedHeaderDisplayTimeInSeconds = true;
    
    void renderHeaderToCache();
    void drawHeader(juce::Graphics& g);
    
    /// Cursors for placing new clips
    ms_t cursorPosition = 0;
    ms_t previewCursorPosition = 0;
    bool cursorVisible = false;
    bool previewCursorVisible = false;
    
    // Methods for cursor handling
    void setCursorPosition(ms_t time);
    void showCursor(bool shouldShow);
    void setPreviewCursorPosition(ms_t time);
    void showPreviewCursor(bool shouldShow);
    ms_t getCursorPosition() const { return cursorPosition; }
    bool shouldShowClipText(const juce::Rectangle<float>& clipBounds, float iconSize) const;
    
    juce::String generateDuplicateClipId(const juce::String& originalId);
    juce::String generateUniqueClipId(const juce::Array<MovementClip>& existingClips, const juce::String& baseId);
    juce::String generateUniqueClipId(const juce::Array<ActionClip>& existingClips, const juce::String& baseId);
    static juce::String makeUniqueClipId(const juce::Array<juce::String>& existingIds, const juce::String& baseId, const juce::String& defaultLabel);

    // Shared by pasteClips and insertTimelineAtCursor: offsets source's clips so their earliest
    // start lands on timeOffset, assigns collision-free ids, and adds them into targetTimeline.
    void insertClipsIntoTimeline(int targetTimelineIndex, TimelineModel* targetTimeline, const TimelineModel& source,
                                 ms_t timeOffset, bool selectInserted);

    std::unique_ptr<ClipEditorDialogManager> clipEditorManager;
    PointSelection* pPointSelectionControl = nullptr;
    AmbiSourceSet* pSourceSet = nullptr;
    void syncTimelineSelectionToPointSelection();
    void syncPointSelectionToTimelineSelection();
    
    std::function<void(const juce::AttributedString&)> statusMessageFunction;
    juce::String generateClipFullInfo(int timelineIndex, int layerIndex, int clipIndex, bool isMovementClip, const Clip& clip) const;
    juce::Colour getClipColourFromTimeline(int timelineIndex) const;
    
    // Timeline validation state
    struct TimelineValidationState
    {
        bool isValid = true;
        bool hasClips = false;
    };
    juce::Array<TimelineValidationState> timelineValidationStates;
    
    // Methods for timeline management
    void updateTimelineValidationStates();
    void validateTimelineSelection();
    void syncTimelinesToGroupCount();
    
    ClipboardData clipboard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TimelineComponent)
};
