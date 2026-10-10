/*
================================================================================
    This file is part of the ICST AmbiPlugins.

    ICST AmbiPlugins are free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    ICST AmbiPlugins are distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with the ICSTAmbiPlugins.  If not, see <http://www.gnu.org/licenses/>.
================================================================================
*/

#pragma once
#include "JuceHeader.h"
#include "DistanceEncodingParams.h"
#include "CustomOscTarget.h"
#include "CustomOscInput.h"
#include "StandardOscTarget.h"


#define DEFAULT_RECEIVE_FLAG		false
#define DEFAULT_RECEIVE_PORT		50001
#define DEFAULT_HANDLE_STANDARD_FORMAT_FLAG true
#define DEFAULT_SEND_FLAG			true
#define DEFAULT_SEND_PORT			50000
#define DEFAULT_SEND_HOST			"127.0.0.1"
#define DEFAULT_SEND_INTERVAL		50
#define DEFAULT_SEND_EXT_MASTER_FLAG		false
#define DEFAULT_SEND_EXT_INTERVAL_MS		50
#define DEFAULT_SEND_EXT_CONTINUOUS_FLAG    false
#define DEFAULT_DIST_ENC_FLAG		true
#define DEFAULT_DOPPLER_ENC_FLAG	false
#define DEFAULT_BYPASS_BLAUERT_FLAG false
#define DEFAULT_BLAUERT_INTENSITY   0.5
#define DEFAULT_BLAUERT_HEIGHT_ONLY_MODE false
#define DEFAULT_HIDE_WARNINGS       false
#define DEFAULT_AMBI_ORDER          1
#define DEFAULT_ANIMATOR_ON         false
#define DEFAULT_ANIMATOR_AUTOFOLLOW true
#define DEFAULT_ANIMATOR_DISPLAY_TIME_IN_SECONDS true
// Spanning both layers together is the least surprising default: the Animator holds a group
// for the whole of its arrangement rather than handing it back and forth between clips.
#define DEFAULT_ANIMATOR_CONTROL_MODE AnimatorControlMode::CombinedSpan
#define MAXIMUM_NUMBER_OF_GROUPS    8
#define MULTI_ENCODER_MODE (MAX_NUM_INPUT > 1)

// How the Animator and host automation share a group when both want to drive it.
//
// Both write the same destinations (position, rotation, stretch) and there is no inherent
// arbitration, so one of them has to be given priority and for how long. Narrower modes leave more
// to automation; wider ones make the Animator's result predictable.
//
// Only ever APPEND - the value is persisted as a raw int.
enum class AnimatorControlMode
{
    WhileEnabled = 0,  // the Animator owns its groups for as long as it is switched on
    PerLayerSpan,      // ...from the first to the last clip, movement and action spans separately
    CombinedSpan,      // ...from the first to the last clip of either layer, the two kept in step
    DuringClipsOnly    // ...only while a clip is actually playing; automation has the gaps
};

class AnimatorSettings
{
public:
    bool enable;
    bool autoFollow;
    bool displayTimeInSeconds; // UI display only - stored clip/timeline data always stays in milliseconds
    AnimatorControlMode controlMode;
};

class EncoderSettings
{
public:
	EncoderSettings();
	~EncoderSettings();
	XmlElement* getAsXmlElement(String tagName) const;
	void loadFromXml(XmlElement* xml_element);
    int getAmbiChannelCount() const;
    
    bool oscReceiveFlag;
	int oscReceivePort;
    bool oscHandleStandardFormatFlag;
    
	bool oscSendFlag;
	int oscSendPort;
	String oscSendTargetHost;
	int oscSendIntervalMs;
	
	bool oscSendExtMasterFlag;
	int oscSendExtIntervalMs;
    bool oscSendExtContinuousFlag;

    std::unique_ptr<StandardOscTarget> oscSendExtXyz;
    std::unique_ptr<StandardOscTarget> oscSendExtAed;
    std::unique_ptr<StandardOscTarget> oscSendExtXyzIndex;
    std::unique_ptr<StandardOscTarget> oscSendExtAedIndex;
    
	OwnedArray<CustomOscTarget> customOscTargets;
    OwnedArray<CustomOscInput> customOscInput;
    
    int ambiOrder;
    
	bool distanceEncodingFlag;
    DistanceEncodingParams distanceEncodingParams;
	
    bool bypassBlauertFlag;
    double blauertIntensity;
    bool blauertHeightOnlyMode;
    
	bool dopplerEncodingFlag;

    bool hideWarnings;
    
    AnimatorSettings animatorSettings;
};
