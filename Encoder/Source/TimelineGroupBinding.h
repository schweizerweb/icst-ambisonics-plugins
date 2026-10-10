#pragma once
#include "JuceHeader.h"
#include "../../Common/AmbiDataSet.h"

// How an Animator timeline maps onto a source group.
//
// Timeline N is bound to group slot N - the RAW index, not the N-th *enabled* group.
//
// That distinction is the whole point of this file. The binding used to go through
// getActiveGroup(), which walks the enabled groups and returns the N-th of those. Because
// AmbiDataSet::removeGroup() only soft-deletes (setEnabled(false)) and leaves the slot in place,
// deleting a group silently shifted every timeline after it onto a different group: remove group 1
// of 2 and timeline 1 - with all of group 1's clips - started driving group 2, while timeline 2 was
// left with nothing. Addressing the slot directly means a deleted group simply leaves its own
// timeline unbound, and no other timeline moves.
//
// A timeline is "bound" when its slot exists AND that group is enabled; everything else (drawing it
// greyed, refusing to open its clip editor, reporting it as invalid) follows from that one test.
namespace TimelineGroupBinding
{
    // Number of timeline slots the project can address - one per group slot, enabled or not, so a
    // disabled group keeps its timeline (and its clips) for when it comes back.
    inline int slotCount(const AmbiDataSet* sourceSet)
    {
        return sourceSet != nullptr ? sourceSet->groupCount() : 0;
    }

    // The group this timeline drives, or nullptr if the slot is missing or its group is disabled.
    inline AmbiGroup* groupForTimeline(const AmbiDataSet* sourceSet, int timelineIndex)
    {
        if (sourceSet == nullptr || timelineIndex < 0 || timelineIndex >= sourceSet->groupCount())
            return nullptr;

        auto* group = sourceSet->getGroup(timelineIndex);
        return (group != nullptr && group->getEnabled()) ? group : nullptr;
    }

    inline bool isTimelineBound(const AmbiDataSet* sourceSet, int timelineIndex)
    {
        return groupForTimeline(sourceSet, timelineIndex) != nullptr;
    }
}
