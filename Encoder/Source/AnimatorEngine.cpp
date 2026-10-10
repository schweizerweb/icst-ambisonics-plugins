#include "AnimatorEngine.h"
#include "TimelineGroupBinding.h"
#include "../../Common/MathHelper.h"
#include "../../Common/PerlinNoise.h"

AnimatorEngine::AnimatorEngine()
{
}

void AnimatorEngine::reset(juce::OwnedArray<TimelineModel>* timelines, AmbiSourceSet* sourceSet, double sampleRate_, AnimatorSettings* animatorSettings)
{
    // Held for the whole function: copyTimelines() below walks the caller's live array, and the
    // host may call this from a thread other than the one editing it. See getTimelinesLock().
    const juce::ScopedLock lock(timelinesLock);

    // Store references
    sampleRate = sampleRate_;
    pSourceSet = sourceSet;
    pAnimatorSettings = animatorSettings;
    
    // Copy only valid timelines (up to groupCount)
    copyTimelines(timelines);
    
    // Reset state
    releaseAllOwnership();
    activeMovements.clear();
    activeActions.clear();
    clipSchedule.clear();
    nextScheduledClipIndex = 0;
    lastPositionMs = 0;
    
    // Build clip schedule only for valid timelines
    int maxValidTimelines = pSourceSet ? pSourceSet->groupCount() : 0;
    for (int timelineIdx = 0; timelineIdx < copiedTimelines.size() && timelineIdx < maxValidTimelines; ++timelineIdx)
    {
        auto* timeline = copiedTimelines[timelineIdx];
        
        // Schedule movement clips
        for (int clipIdx = 0; clipIdx < timeline->movement.clips.size(); ++clipIdx)
        {
            const auto& clip = timeline->movement.clips[clipIdx];
            ClipSchedule schedule{timelineIdx, clipIdx, clip.start, clip.end(), true};
            clipSchedule.add(schedule);
        }
        
        // Schedule action clips
        for (int clipIdx = 0; clipIdx < timeline->actions.clips.size(); ++clipIdx)
        {
            const auto& clip = timeline->actions.clips[clipIdx];
            ClipSchedule schedule{timelineIdx, clipIdx, clip.start, clip.end(), false};
            clipSchedule.add(schedule);
        }
    }
    
    // Per-timeline clip spans, for the control modes that own a group between clips as well as
    // during them.
    timelineSpans.clearQuick();
    timelineSpans.resize(copiedTimelines.size());

    for (int timelineIdx = 0; timelineIdx < copiedTimelines.size(); ++timelineIdx)
    {
        auto& span = timelineSpans.getReference(timelineIdx);
        auto* timeline = copiedTimelines[timelineIdx];
        if (timeline == nullptr) continue;

        for (const auto& clip : timeline->movement.clips)
        {
            span.movementStart = span.hasMovement ? juce::jmin(span.movementStart, clip.start) : clip.start;
            span.movementEnd   = span.hasMovement ? juce::jmax(span.movementEnd, clip.end())   : clip.end();
            span.hasMovement = true;
        }

        for (const auto& clip : timeline->actions.clips)
        {
            span.actionStart = span.hasAction ? juce::jmin(span.actionStart, clip.start) : clip.start;
            span.actionEnd   = span.hasAction ? juce::jmax(span.actionEnd, clip.end())   : clip.end();
            span.hasAction = true;
        }
    }

    // Sort clips by start time
    std::sort(clipSchedule.begin(), clipSchedule.end());
    
    // Mark that we need to pre-render on first process call
    needsPreRender = true;
}

void AnimatorEngine::processAnimationAt(ms_t positionMs)
{
    // Handle pre-rendering on first call after reset
    if (needsPreRender)
    {
        preRenderMovements();
        needsPreRender = false;
    }

    // A backward jump means the host (or the Animator's own cursor) seeked - e.g. a loop restart,
    // or clicking earlier on the timeline while playing. nextScheduledClipIndex only ever advances
    // forward (see updateActiveMovements()), so without this, any clip that starts earlier than the
    // current scan position would simply never be re-triggered after a seek. Clearing and rescanning
    // the whole (sorted) schedule re-evaluates every clip against the new position, correctly
    // restarting whichever ones should be active - startMovementClip()/startActionClip() already
    // recapture whatever initial state they need per clip.
    if (positionMs < lastPositionMs)
    {
        activeMovements.clear();
        activeActions.clear();
        nextScheduledClipIndex = 0;
    }

    // Update active movements based on current position
    updateActiveMovements(positionMs);
    
    // Process all active movements
    processActiveMovements(positionMs);
    processActiveActions(positionMs);
    
    updateOwnership(positionMs);

    lastPositionMs = positionMs;
}

void AnimatorEngine::copyTimelines(juce::OwnedArray<TimelineModel>* sourceTimelines)
{
    copiedTimelines.clear();
    
    // Only copy timelines up to the number of valid groups
    int maxValidTimelines = pSourceSet ? pSourceSet->groupCount() : 0;
    
    for (int i = 0; i < sourceTimelines->size() && i < maxValidTimelines; ++i)
    {
        auto* timeline = (*sourceTimelines)[i];
        auto* newTimeline = new TimelineModel();
        
        // Copy movement clips
        for (const auto& clip : timeline->movement.clips)
            newTimeline->movement.clips.add(clip);
        
        // Copy action clips
        for (const auto& clip : timeline->actions.clips)
            newTimeline->actions.clips.add(clip);
            
        copiedTimelines.add(newTimeline);
    }
}


void AnimatorEngine::preRenderMovements()
{
    // Pre-render all movement clips that have defined start points
    for (int timelineIdx = 0; timelineIdx < copiedTimelines.size(); ++timelineIdx)
    {
        auto* timeline = copiedTimelines[timelineIdx];
        
        for (const auto& clip : timeline->movement.clips)
        {
            if (clip.useStartPoint)
            {
                preRenderMovementClip(timelineIdx, clip);
            }
        }
    }
}

void AnimatorEngine::preRenderMovementClip(int timelineIndex, const MovementClip& clip)
{
    // Calculate number of frames at audio block resolution
    const double clipDurationSeconds = clip.length / 1000.0;
    const int totalFrames = static_cast<int>(std::ceil(clipDurationSeconds * sampleRate / 512.0));
    
    juce::Array<juce::Vector3D<double>> frames;
    
    for (int frame = 0; frame < totalFrames; ++frame)
    {
        const double progress = static_cast<double>(frame) / (totalFrames - 1);
        
        // Create a temporary ActiveMovement object
        ActiveMovement tempMovement(timelineIndex, clip, 0);
        auto position = calculateMovementPosition(tempMovement, progress);
        frames.add(position);
    }
}

void AnimatorEngine::updateActiveMovements(ms_t currentTimeMs)
{
    // Check for new clips starting
    while (nextScheduledClipIndex < clipSchedule.size() &&
           clipSchedule[nextScheduledClipIndex].start <= currentTimeMs)
    {
        const auto& schedule = clipSchedule[nextScheduledClipIndex];
        
        if (schedule.timelineIndex < (pSourceSet ? pSourceSet->groupCount() : 0) &&
            TimelineGroupBinding::groupForTimeline(pSourceSet, schedule.timelineIndex))
        {
            auto* timeline = copiedTimelines[schedule.timelineIndex];
            
            if (schedule.isMovement)
            {
                const auto& clip = timeline->movement.clips[schedule.clipIndex];
                ms_t elapsedTime = currentTimeMs - schedule.start;

                if (elapsedTime < clip.length && !clip.muted)
                {
                    startMovementClip(schedule.timelineIndex, clip, currentTimeMs, elapsedTime);
                }
            }
            else
            {
                // Handle action clips
                const auto& clip = timeline->actions.clips[schedule.clipIndex];
                ms_t elapsedTime = currentTimeMs - schedule.start;

                if (elapsedTime < clip.length && !clip.muted)
                {
                    startActionClip(schedule.timelineIndex, clip, currentTimeMs, elapsedTime);
                }
            }
        }
        
        nextScheduledClipIndex++;
    }
    
    // Remove finished movements
    for (int i = activeMovements.size() - 1; i >= 0; --i)
    {
        const auto& movement = activeMovements[i];
        bool shouldRemove = false;
        
        if (currentTimeMs >= movement.actualStartTime + movement.clip.length ||
            !pSourceSet ||
            movement.timelineIndex >= pSourceSet->groupCount() ||
            !TimelineGroupBinding::groupForTimeline(pSourceSet, movement.timelineIndex))
        {
            shouldRemove = true;
        }
        
        if (shouldRemove)
        {
            activeMovements.remove(i);
        }
    }
    
    // Remove finished actions
    for (int i = activeActions.size() - 1; i >= 0; --i)
    {
        const auto& action = activeActions[i];
        bool shouldRemove = false;
        
        if (currentTimeMs >= action.actualStartTime + action.clip.length ||
            !pSourceSet ||
            action.timelineIndex >= pSourceSet->groupCount() ||
            !TimelineGroupBinding::groupForTimeline(pSourceSet, action.timelineIndex))
        {
            shouldRemove = true;
        }
        
        if (shouldRemove)
        {
            clearJitterOffsets(action);
            activeActions.remove(i);
        }
    }
}

void AnimatorEngine::startMovementClip(int timelineIndex, const MovementClip& clip, ms_t currentTimeMs, ms_t elapsedTime)
{
    // Remove any existing movement for this timeline
    for (int i = activeMovements.size() - 1; i >= 0; --i)
    {
        if (activeMovements[i].timelineIndex == timelineIndex)
        {
            activeMovements.remove(i);
        }
    }
    
    // Start new movement with adjusted start time - use the constructor with elapsedTime
    ActiveMovement newMovement(timelineIndex, clip, currentTimeMs - elapsedTime, elapsedTime);

    // Capture the one-time start state (see AnimatorMath.h - shared with the clip editors' preview)
    newMovement.startState = AnimatorMath::computeMovementStartState(clip, getGroupPosition(timelineIndex));

    activeMovements.add(newMovement);
}

void AnimatorEngine::processActiveMovements(ms_t currentTimeMs)
{
    if (!pSourceSet) return;
    
    for (auto& movement : activeMovements)
    {
        // Skip if timeline index is invalid or group doesn't exist
        if (movement.timelineIndex >= pSourceSet->groupCount() ||
            !TimelineGroupBinding::groupForTimeline(pSourceSet, movement.timelineIndex))
        {
            continue;
        }

        // Muting can be toggled while this clip is already playing - check live rather than
        // only at scheduling time, so it takes effect immediately.
        if (movement.clip.muted)
            continue;
        
        // Calculate progress based on the actual start time and current time
        ms_t timeInMovement = currentTimeMs - movement.actualStartTime;
        double progress = static_cast<double>(timeInMovement) / movement.clip.length;
        
        // Clamp progress to [0, 1] to handle edge cases
        progress = juce::jlimit(0.0, 1.0, progress);

        // The clip's speed curve warps progress in place, so everything downstream - repetitions,
        // palindrome, the movement curve itself - is untouched by easing. A clip with no curve
        // returns progress unchanged.
        progress = AnimatorMath::applyEasing(movement.clip, progress);

        auto position = calculateMovementPosition(movement, progress);

        pSourceSet->setGroupXyz(movement.timelineIndex, position.x, position.y, position.z, true);
    }
}

juce::Vector3D<double> AnimatorEngine::getGroupPosition(int timelineIndex)
{
    if (pSourceSet &&
        timelineIndex < pSourceSet->groupCount() &&
        pSourceSet->getActiveGroup(timelineIndex))
    {
        return pSourceSet->getActiveGroup(timelineIndex)->getVector3D();
    }
    
    // Return default position if group doesn't exist
    return juce::Vector3D<double>(0.0, 0.0, 0.0);
}

juce::Vector3D<double> AnimatorEngine::calculateMovementPosition(const ActiveMovement& activeMovement, double progress)
{
    const auto& clip = activeMovement.clip;

    // Circle recomputes its radius live on every call when !useStartPoint (a pre-existing quirk,
    // see AnimatorMath.h) - only that case needs a fresh reference position; everything else
    // already has what it needs cached in activeMovement.startState.
    //
    // Deliberately NOT generalised to the other centre-relative types (Lissajous/Rose/Helix/
    // RandomWalk): they all read startState.startOffset, captured once. A live recompute works for
    // Circle only because the group is already on the circle, so the recomputed radius is self-
    // consistent; for the others the clip is itself setting the group position, so recomputing from
    // it every tick would be a feedback loop and the amplitude would drift.
    juce::Vector3D<double> currentReferencePosition;
    if (clip.movementType == MovementType::Circle && !clip.useStartPoint)
        currentReferencePosition = getGroupPosition(activeMovement.timelineIndex);

    return AnimatorMath::calculatePosition(clip, progress, activeMovement.startState, currentReferencePosition);
}

void AnimatorEngine::setAnimatorState(bool enable)
{
    // getAnimatorState() already guards this; without the same check here a caller reaching the
    // toggle before the engine has been armed would dereference null.
    if (pAnimatorSettings == nullptr)
        return;

    bool change = (enable != pAnimatorSettings->enable);
    if(change)
    {
        pAnimatorSettings->enable = enable;

        // Switching the Animator off must hand every group back immediately, or automation would
        // stay blocked on whichever groups happened to be mid-clip.
        if (!enable)
            releaseAllOwnership();

        sendChangeMessage();
        if(enable)
        {
            // TODO reset();
        }
    }
}

void AnimatorEngine::setAutoFollow(bool enable)
{
    bool change = (enable != pAnimatorSettings->autoFollow);
    if(change)
    {
        pAnimatorSettings->autoFollow = enable;
        sendChangeMessage();
    }
}

bool AnimatorEngine::getAnimatorState()
{
    return (pAnimatorSettings != nullptr && pAnimatorSettings->enable);
}

bool AnimatorEngine::getAutoFollow()
{
    return (pAnimatorSettings != nullptr && pAnimatorSettings->autoFollow);
}

void AnimatorEngine::setDisplayTimeInSeconds(bool enable)
{
    if (pAnimatorSettings == nullptr)
        return;

    bool change = (enable != pAnimatorSettings->displayTimeInSeconds);
    if (change)
    {
        pAnimatorSettings->displayTimeInSeconds = enable;
        sendChangeMessage();
    }
}

void AnimatorEngine::setControlMode(AnimatorControlMode mode)
{
    if (pAnimatorSettings == nullptr || pAnimatorSettings->controlMode == mode)
        return;

    pAnimatorSettings->controlMode = mode;

    // The new mode may own less than the old one did, and updateOwnership() only runs while the
    // transport is moving - so hand everything back now and let the next tick re-claim what the new
    // mode actually wants. Without this, narrowing the mode could leave a group blocked for good.
    releaseAllOwnership();

    sendChangeMessage();
}

AnimatorControlMode AnimatorEngine::getControlMode() const
{
    return pAnimatorSettings != nullptr ? pAnimatorSettings->controlMode
                                        : DEFAULT_ANIMATOR_CONTROL_MODE;
}

bool AnimatorEngine::getDisplayTimeInSeconds()
{
    return (pAnimatorSettings != nullptr && pAnimatorSettings->displayTimeInSeconds);
}

void AnimatorEngine::startActionClip(int timelineIndex, const ActionClip& clip, ms_t currentTimeMs, ms_t elapsedTime)
{
    // Remove any existing action for this timeline, clearing any jitter it left active first -
    // otherwise a source could be left stuck at a stray random offset if the replacing clip
    // doesn't also use Jitter.
    for (int i = activeActions.size() - 1; i >= 0; --i)
    {
        if (activeActions[i].timelineIndex == timelineIndex)
        {
            clearJitterOffsets(activeActions[i]);
            activeActions.remove(i);
        }
    }

    // Start new action
    ActiveAction newAction(timelineIndex, clip, currentTimeMs - elapsedTime, elapsedTime);

    // Capture the group's state once, at clip start - both stretch and orientation. Rotation actions
    // that don't define an absolute start angle sweep relative to this captured orientation, so that
    // a clip rotating "by 90 degrees" adds to whatever the user/OSC had set rather than overriding it.
    if (pSourceSet && timelineIndex < pSourceSet->groupCount())
    {
        if (auto* group = pSourceSet->getActiveGroup(timelineIndex))
        {
            newAction.initialStretch = group->getStretch();
            newAction.hasInitialState = true;

            newAction.initialRotation = group->getRotation();
            newAction.hasInitialRotation = true;
        }
    }

    // Jitter: cache which sources belong to this group now, once, so processJitterAction() doesn't
    // need to rescan pSourceSet every call. There's no public "get group member at index" API - the
    // established pattern (GroupPointsSelectionComponent) is this reverse lookup instead.
    bool clipHasJitter = false;
    for (const auto& actionDef : clip.actions)
        if (actionDef.getAction() == ActionType::Jitter)
            clipHasJitter = true;

    if (clipHasJitter && pSourceSet)
    {
        if (auto* targetGroup = (timelineIndex < pSourceSet->groupCount()) ? pSourceSet->getActiveGroup(timelineIndex) : nullptr)
        {
            for (int i = 0; i < pSourceSet->size(); ++i)
            {
                if (auto* source = pSourceSet->get(i))
                {
                    if (source->getGroup() == targetGroup)
                        newAction.jitterSourceIndices.add(i);
                }
            }
            newAction.hasJitterState = true;
        }
    }

    activeActions.add(newAction);
}

void AnimatorEngine::clearJitterOffsets(const ActiveAction& activeAction)
{
    if (!pSourceSet || !activeAction.hasJitterState) return;

    for (int srcIndex : activeAction.jitterSourceIndices)
        if (auto* source = pSourceSet->get(srcIndex))
            source->setJitterOffset(juce::Vector3D<double>());
}

void AnimatorEngine::updateOwnership(ms_t positionMs)
{
    if (pSourceSet == nullptr || pAnimatorSettings == nullptr)
        return;

    const auto mode = pAnimatorSettings->controlMode;

    auto within = [positionMs](ms_t from, ms_t to) { return positionMs >= from && positionMs <= to; };

    for (int timelineIndex = 0; timelineIndex < pSourceSet->groupCount(); ++timelineIndex)
    {
        auto* group = TimelineGroupBinding::groupForTimeline(pSourceSet, timelineIndex);
        if (group == nullptr)
            continue;

        const auto span = (timelineIndex < timelineSpans.size()) ? timelineSpans[timelineIndex]
                                                                 : TimelineSpan();

        // A property is only ever owned if the timeline has clips that drive it at all - an action
        // clip never takes the position away from automation, and vice versa.
        bool ownPosition = false, ownRotation = false, ownStretch = false;

        switch (mode)
        {
            case AnimatorControlMode::WhileEnabled:
                ownPosition = span.hasMovement;
                ownRotation = ownStretch = span.hasAction;
                break;

            case AnimatorControlMode::PerLayerSpan:
                ownPosition = span.hasMovement && within(span.movementStart, span.movementEnd);
                ownRotation = ownStretch = span.hasAction && within(span.actionStart, span.actionEnd);
                break;

            case AnimatorControlMode::CombinedSpan:
            {
                // One span covering both layers, so position and rotation/stretch are handed over
                // at the same two instants instead of at four different ones.
                bool any = false;
                ms_t from = 0, to = 0;

                if (span.hasMovement) { from = span.movementStart; to = span.movementEnd; any = true; }

                if (span.hasAction)
                {
                    from = any ? juce::jmin(from, span.actionStart) : span.actionStart;
                    to   = any ? juce::jmax(to,   span.actionEnd)   : span.actionEnd;
                    any = true;
                }

                const bool inside = any && within(from, to);
                ownPosition = span.hasMovement && inside;
                ownRotation = ownStretch = span.hasAction && inside;
                break;
            }

            case AnimatorControlMode::DuringClipsOnly:
            default:
            {
                for (const auto& movement : activeMovements)
                    if (movement.timelineIndex == timelineIndex && !movement.clip.muted)
                        ownPosition = true;

                for (const auto& action : activeActions)
                {
                    if (action.timelineIndex != timelineIndex || action.clip.muted)
                        continue;

                    for (const auto& actionDef : action.clip.actions)
                    {
                        if (actionDef.getTiming() == TimingType::None)
                            continue;

                        if (AnimatorMath::isRotationAction(actionDef.getAction()))
                            ownRotation = true;
                        else if (actionDef.getAction() == ActionType::Stretch)
                            ownStretch = true;
                    }
                }
                break;
            }
        }

        group->setAnimatorOwnsPosition(ownPosition);
        group->setAnimatorOwnsRotation(ownRotation);
        group->setAnimatorOwnsStretch(ownStretch);
    }
}

void AnimatorEngine::releaseAllOwnership()
{
    if (pSourceSet == nullptr)
        return;

    // Everything the Animator can claim - used when the engine resets or is switched off, where
    // nothing should stay blocked.
    for (int i = 0; i < pSourceSet->groupCount(); ++i)
    {
        if (auto* group = pSourceSet->getGroup(i))
        {
            group->setAnimatorOwnsPosition(false);
            group->setAnimatorOwnsRotation(false);
            group->setAnimatorOwnsStretch(false);
        }
    }
}

void AnimatorEngine::processActiveActions(ms_t currentTimeMs)
{
    if (!pSourceSet) return;
    
    for (auto& action : activeActions)
    {
        // Skip if timeline index is invalid or group doesn't exist
        if (action.timelineIndex >= pSourceSet->groupCount() ||
            !TimelineGroupBinding::groupForTimeline(pSourceSet, action.timelineIndex))
        {
            continue;
        }
        
        // Calculate time delta since last processing for THIS action
        ms_t timeDelta = currentTimeMs - action.lastProcessTime;
        if (timeDelta <= 0) continue;

        // Muting can be toggled while this clip is already playing - check live rather than only
        // at scheduling time. Still advance lastProcessTime so an eventual unmute doesn't hand
        // Jitter a huge backlogged timeDelta all at once. Rotation and Stretch need no such care:
        // both are absolute functions of progress, so they simply snap back to correct on the first
        // tick after an unmute.
        if (action.clip.muted)
        {
            action.lastProcessTime = currentTimeMs;
            clearJitterOffsets(action);
            continue;
        }

        // Calculate progress for clip timing
        ms_t timeInAction = currentTimeMs - action.actualStartTime;
        double progress = (action.clip.length > 0) ?
            static_cast<double>(timeInAction) / action.clip.length : 0.0;
        progress = juce::jlimit(0.0, 1.0, progress);

        // Warped once here, so Stretch and Rotation below both inherit the clip's speed curve from
        // a single call. Jitter is deliberately unaffected: it reads wall-clock elapsed time, not
        // progress, so there is nothing to warp (the same reason it ignores cycleState).
        progress = AnimatorMath::applyEasing(action.clip, progress);

        // One clip-wide cycle state, shared by every action in this clip - Stretch gets its
        // progress remapped to replay/palindrome. Rotation uses AnimatorMath::rotationPhase()
        // instead, because a repeated rotation should CONTINUE turning rather than restart (see
        // that function's comment). Jitter deliberately ignores both - continuous noise has no
        // forward/backward notion, so it's left untouched below.
        const auto cycleState = AnimatorMath::computeCycleState(progress, action.clip.repetitions, action.clip.palindrome);

        // Process all non-rotation actions in this clip. Rotation is handled once for the whole
        // clip below, since all three axes combine into a single orientation.
        for (const auto& actionDef : action.clip.actions)
        {
            if (actionDef.getAction() == ActionType::Stretch)
            {
                // Keep full stretch functionality including initial state
                processStretchAction(action.timelineIndex, actionDef, cycleState.cycleProgress, action);
            }
            else if (actionDef.getAction() == ActionType::Jitter)
            {
                processJitterAction(action.timelineIndex, actionDef, action, currentTimeMs);
            }
        }

        // Rotation: one absolute orientation computed from progress, applied in a single call. This
        // replaces an incremental per-tick rotateGroup(), which is what used to make seeking,
        // muting and clip-end overshoot each land on the wrong angle.
        const auto rotation = AnimatorMath::computeClipRotation(
            action.clip,
            AnimatorMath::rotationPhase(progress, action.clip.repetitions, action.clip.palindrome),
            action.initialRotation, action.hasInitialRotation);

        // hasRotation == false means "leave the orientation alone", not "reset it to identity" -
        // mirroring how processStretchAction() leaves stretch untouched for TimingType::None.
        if (rotation.hasRotation)
        {
            pSourceSet->setGroupRotation(action.timelineIndex, rotation.orientation, true);
        }

        // Update last process time for THIS action
        action.lastProcessTime = currentTimeMs;
    }
}

void AnimatorEngine::processStretchAction(int timelineIndex, const ActionDefinition& actionDef, double progress, const ActiveAction& activeAction)
{
    if (!pSourceSet || timelineIndex >= pSourceSet->groupCount()) return;
    if (actionDef.getTiming() == TimingType::None) return; // matches the original: "leave stretch untouched", not "set it to 1.0"

    const double currentStretch = AnimatorMath::calculateStretch(actionDef, progress, activeAction.clip.length,
                                                                   activeAction.initialStretch, activeAction.hasInitialState);

    pSourceSet->setGroupStretch(timelineIndex, currentStretch, true);
}

void AnimatorEngine::processJitterAction(int /*timelineIndex*/, const ActionDefinition& actionDef, const ActiveAction& activeAction, ms_t currentTimeMs)
{
    if (!pSourceSet || !activeAction.hasJitterState) return;

    const double elapsedSeconds = (currentTimeMs - activeAction.actualStartTime) / 1000.0;
    const double t = elapsedSeconds * actionDef.getJitterSpeed();
    const double intensity = actionDef.getValue();

    for (int srcIndex : activeAction.jitterSourceIndices)
    {
        auto* source = pSourceSet->get(srcIndex);
        if (source == nullptr) continue;

        const double nx = PerlinNoise::noise1D(AnimatorMath::jitterSeed(activeAction.clip.id, srcIndex, 0), t);
        const double ny = PerlinNoise::noise1D(AnimatorMath::jitterSeed(activeAction.clip.id, srcIndex, 1), t);
        const double nz = PerlinNoise::noise1D(AnimatorMath::jitterSeed(activeAction.clip.id, srcIndex, 2), t);

        // Recomputed fresh from (seed, t) every call - never incremented - so this is automatically
        // seek/loop-safe, and stays a constant-amplitude wobble regardless of whatever the group's
        // own rotation/stretch/movement happen to be doing concurrently (getAbsSourcePoint() adds
        // this on top of that, rather than it being baked into the source's own stored position).
        source->setJitterOffset(juce::Vector3D<double>(nx, ny, nz) * intensity);
    }
}
