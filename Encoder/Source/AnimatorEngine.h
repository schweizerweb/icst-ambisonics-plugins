#pragma once

#include <JuceHeader.h>
#include "TimelineModel.h"
#include "AnimatorMath.h"
#include "../../Common/AmbiSourceSet.h"
#include "EncoderSettings.h"

class AnimatorEngine: public ChangeBroadcaster
{
public:
    AnimatorEngine();
    
    void reset(juce::OwnedArray<TimelineModel>* timelines, AmbiSourceSet* sourceSet, double sampleRate, AnimatorSettings* animatorSettings);
    void processAnimationAt(ms_t positionMs);
    
    void setAnimatorState(bool enable);
    void setAutoFollow(bool enable);
    void setDisplayTimeInSeconds(bool enable);
    void setControlMode(AnimatorControlMode mode);
    AnimatorControlMode getControlMode() const;

    bool getAnimatorState();
    bool getAutoFollow();
    bool getDisplayTimeInSeconds();

    // Guards the LIVE timelines array against reset() reading it while the message thread replaces
    // it wholesale.
    //
    // reset() is the only thing that touches that array from outside the message thread - the host
    // can call it via prepareToPlay() or AudioProcessor::reset() - and it walks every timeline to
    // build its own copy. Undo/redo clears and rebuilds the entire array, so without this the two
    // can collide on an array mid-destruction. Ordinary playback does NOT take this lock:
    // processAnimationAt() only ever reads copiedTimelines, which is private to the engine.
    const juce::CriticalSection& getTimelinesLock() const { return timelinesLock; }

private:
    struct ActiveMovement
    {
        int timelineIndex = 0;
        MovementClip clip;
        ms_t actualStartTime = 0; // The actual time when this movement should have started
        ms_t elapsedTime = 0; // How much time has already elapsed when starting

        // The whole captured start state, not loose copies of its fields - calculateMovementPosition()
        // then passes it straight through to AnimatorMath, so a field added to MovementStartState can
        // never be silently dropped on the way to the engine (the preview stores the whole struct, so
        // dropping one here would make a clip look right in the preview and wrong during playback).
        AnimatorMath::MovementStartState startState;

        ActiveMovement() = default;
        ActiveMovement(int idx, const MovementClip& c, ms_t start, ms_t elapsed = 0)
            : timelineIndex(idx), clip(c), actualStartTime(start), elapsedTime(elapsed) {}

        double getProgress(ms_t currentTimeMs) const
        {
            ms_t timeInMovement = currentTimeMs - actualStartTime;
            return static_cast<double>(timeInMovement) / clip.length;
        }
    };

    struct ActiveAction
    {
        int timelineIndex = 0;
        ActionClip clip;
        ms_t actualStartTime = 0;
        ms_t elapsedTime = 0;
        ms_t lastProcessTime = 0;

        double initialStretch = 1.0;
        bool hasInitialState = false;

        // The group's orientation when this clip started, for rotation actions that don't define an
        // absolute start angle (they sweep relative to this). Spelled out rather than default-
        // constructed because juce::Quaternion<double>() is the ZERO quaternion, not identity.
        juce::Quaternion<double> initialRotation { juce::Vector3D<double>(0.0, 0.0, 0.0), 1.0 };
        bool hasInitialRotation = false;

        // Jitter: global pSourceSet indices of this group's members as of clip start, cached once
        // so processJitterAction() doesn't need to rescan all sources every call.
        juce::Array<int> jitterSourceIndices;
        bool hasJitterState = false;

        ActiveAction() = default;
        ActiveAction(int idx, const ActionClip& c, ms_t start, ms_t elapsed = 0)
            : timelineIndex(idx), clip(c), actualStartTime(start), elapsedTime(elapsed),
            lastProcessTime(start) {}
    };
    
    // Private methods
    void copyTimelines(juce::OwnedArray<TimelineModel>* sourceTimelines);
    void preRenderMovements();
    void preRenderMovementClip(int timelineIndex, const MovementClip& clip);
    void updateActiveMovements(ms_t currentTimeMs);
    void startMovementClip(int timelineIndex, const MovementClip& clip, ms_t currentTimeMs, ms_t elapsedTime);
    void startActionClip(int timelineIndex, const ActionClip& clip, ms_t currentTimeMs, ms_t elapsedTime);
    void processActiveMovements(ms_t currentTimeMs);

    // Animator-over-automation priority - see AmbiGroup::setAnimatorOwns* and AnimatorControlMode.
    //
    // Recomputed in full on every call rather than claimed and released as clips start and stop:
    // the wider control modes own a group between clips too, which a per-clip claim cannot express,
    // and one authoritative pass is far easier to reason about than claims scattered across the
    // movement and action loops.
    void updateOwnership(ms_t positionMs);
    void releaseAllOwnership();

    // First and last clip time per timeline, per layer - the spans the control modes are defined
    // against. Computed once in reset(), since clips can't change without one.
    struct TimelineSpan
    {
        bool hasMovement = false;
        bool hasAction = false;
        ms_t movementStart = 0, movementEnd = 0;
        ms_t actionStart = 0, actionEnd = 0;
    };
    juce::Array<TimelineSpan> timelineSpans;
    void processActiveActions(ms_t currentTimeMs);
    void processSingleAction(int timelineIndex, const ActionDefinition& actionDef, double progress, const ActiveAction& activeAction);
    void processRotationAction(int timelineIndex, const ActionDefinition& actionDef, double progress, const ActiveAction& activeAction);
    void processStretchAction(int timelineIndex, const ActionDefinition& actionDef, double progress, const ActiveAction& activeAction);
    void processJitterAction(int timelineIndex, const ActionDefinition& actionDef, const ActiveAction& activeAction, ms_t currentTimeMs);
    void clearJitterOffsets(const ActiveAction& activeAction);
    
    // Movement calculation - the per-type math lives in AnimatorMath.h (shared with the clip
    // editors' preview); this just adapts an ActiveMovement's cached state to that interface.
    juce::Vector3D<double> calculateMovementPosition(const ActiveMovement& activeMovement, double progress);
    juce::Vector3D<double> getGroupPosition(int timelineIndex);

    // Member variables
    juce::CriticalSection timelinesLock;
    bool needsPreRender = false;
    ms_t lastPositionMs = 0;
    double sampleRate = 44100.0;
    AmbiSourceSet* pSourceSet = nullptr;
    AnimatorSettings* pAnimatorSettings = nullptr;
    
    juce::OwnedArray<TimelineModel> copiedTimelines;
    juce::Array<ActiveMovement> activeMovements;
    juce::Array<ActiveAction> activeActions;
    
    // For efficient clip lookup
    struct ClipSchedule
    {
        int timelineIndex;
        int clipIndex;
        ms_t start;
        ms_t end;
        bool isMovement;
        
        // Add default constructor
        ClipSchedule()
            : timelineIndex(0), clipIndex(0), start(0), end(0), isMovement(false)
        {}
        
        // Parameterized constructor
        ClipSchedule(int tIdx, int cIdx, ms_t s, ms_t e, bool isMov)
            : timelineIndex(tIdx), clipIndex(cIdx), start(s), end(e), isMovement(isMov)
        {}
        
        bool operator<(const ClipSchedule& other) const { return start < other.start; }
    };
    
    juce::Array<ClipSchedule> clipSchedule;
    int nextScheduledClipIndex = 0;
    
    class QuaternionHelper
    {
    public:
        static double vectorDot(const juce::Vector3D<double>& v1, const juce::Vector3D<double>& v2)
        {
            return v1.x * v2.x + v1.y * v2.y + v1.z * v2.z;
        }
        
        static juce::Vector3D<double> vectorCross(const juce::Vector3D<double>& v1, const juce::Vector3D<double>& v2)
        {
            return juce::Vector3D<double>(
                                          v1.y * v2.z - v1.z * v2.y,
                                          v1.z * v2.x - v1.x * v2.z,
                                          v1.x * v2.y - v1.y * v2.x
                                          );
        }
        
        static juce::Quaternion<double> multiplyQuaternions(const juce::Quaternion<double>& q1, const juce::Quaternion<double>& q2)
        {
            // Quaternion multiplication: q1 * q2
            double w = q1.scalar * q2.scalar - vectorDot(q1.vector, q2.vector);
            juce::Vector3D<double> v = q2.vector * q1.scalar + q1.vector * q2.scalar + vectorCross(q1.vector, q2.vector);
            return juce::Quaternion<double>(v, w);
        }
    };
};
