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

#include "EncoderSettings.h"

#define XML_TAG_OSC_RECEIVE	"OscReceive"
#define XML_ATTRIBUTE_HANDLE_STANDARD_FORMAT "HandleStandardFormat"
#define XML_TAG_OSC_HIDE_WARNINGS    "HideWarnings"
#define XML_TAG_OSC_SEND "OscSend"
#define XML_TAG_OSC_SEND_EXT "OscSendExt"
#define XML_TAG_DISTANCE_ENCODING "DistanceEncoding"
#define XML_TAG_BLAUERT_ENCODING "BlauertEncoding"
#define XML_TAG_DOPPLER_ENCODING "DopplerEncoding"
#define XML_TAG_DISPLAY "Display"
#define XML_TAG_ANIMATOR "Animator"
#define XML_TAG_OSC_SEND_EXT_XYZ "Xyz"
#define XML_TAG_OSC_SEND_EXT_AED "Aed"
#define XML_TAG_OSC_SEND_EXT_XYZ_INDEX "XyzIndex"
#define XML_TAG_OSC_SEND_EXT_AED_INDEX "AedIndex"
#define XML_ATTRIBUTE_ENABLE "Enable"
#define XML_ATTRIBUTE_BYPASS "Bypass"
#define XML_ATTRIBUTE_PORT "Port"
#define XML_ATTRIBUTE_HOST "Host"
#define XML_ATTRIBUTE_INTERVAL "Interval"
#define XML_ATTRIBUTE_CONTINUOUS "Continuous"
#define XML_ATTRIBUTE_DISTANCE_SCALER "DistanceScaler"
#define XML_ATTRIBUTE_VALUE "Value"
#define XML_ATTRIBUTE_INTENSITY "Intensity"
#define XML_ATTRIBUTE_HEIGHT_ONLY_MODE "HeightOnlyMode"
#define XML_ATTRIBUTE_AUTO_FOLLOW "AutoFollow"
#define XML_ATTRIBUTE_CONTROL_MODE "ControlMode"
#define XML_ATTRIBUTE_DISPLAY_TIME_IN_SECONDS "DisplayTimeInSeconds"
#define XML_TAG_CUSTOM_OSC_TARGETS "CustomOscTargets"
#define XML_TAG_CUSTOM_OSC_TARGET "CustomOscTarget"
#define XML_TAG_CUSTOM_OSC_INPUTS "CustomOscInputs"
#define XML_TAG_CUSTOM_OSC_INPUT "CustomOscInput"
#define XML_ATTRIBUTE_AMBIORDER "AmbiOrder"

EncoderSettings::EncoderSettings():
	oscReceiveFlag(DEFAULT_RECEIVE_FLAG),
	oscReceivePort(DEFAULT_RECEIVE_PORT),
    oscHandleStandardFormatFlag(DEFAULT_HANDLE_STANDARD_FORMAT_FLAG),
	oscSendFlag(DEFAULT_SEND_FLAG),
	oscSendPort(DEFAULT_SEND_PORT),
	oscSendTargetHost(DEFAULT_SEND_HOST),
	oscSendIntervalMs(DEFAULT_SEND_INTERVAL),
	oscSendExtMasterFlag(DEFAULT_SEND_EXT_MASTER_FLAG), 
	oscSendExtIntervalMs(DEFAULT_SEND_EXT_INTERVAL_MS),
    oscSendExtContinuousFlag(DEFAULT_SEND_EXT_CONTINUOUS_FLAG),
    oscSendExtXyz(new StandardOscTarget()),
    oscSendExtAed(new StandardOscTarget()),
    oscSendExtXyzIndex(new StandardOscTarget()),
    oscSendExtAedIndex(new StandardOscTarget()),
    ambiOrder(DEFAULT_AMBI_ORDER),
    distanceEncodingFlag(DEFAULT_DIST_ENC_FLAG),
    bypassBlauertFlag(DEFAULT_BYPASS_BLAUERT_FLAG),
    blauertIntensity(DEFAULT_BLAUERT_INTENSITY),
    blauertHeightOnlyMode(DEFAULT_BLAUERT_HEIGHT_ONLY_MODE),
    dopplerEncodingFlag(DEFAULT_DOPPLER_ENC_FLAG),
    hideWarnings(DEFAULT_HIDE_WARNINGS)
{
    animatorSettings.enable = DEFAULT_ANIMATOR_ON;
    animatorSettings.autoFollow = DEFAULT_ANIMATOR_AUTOFOLLOW;
    animatorSettings.displayTimeInSeconds = DEFAULT_ANIMATOR_DISPLAY_TIME_IN_SECONDS;
    animatorSettings.controlMode = DEFAULT_ANIMATOR_CONTROL_MODE;
}

EncoderSettings::~EncoderSettings()
{
}

XmlElement* EncoderSettings::getAsXmlElement(String tagName) const
{
	XmlElement* element = new XmlElement(tagName);
    element->setAttribute(XML_ATTRIBUTE_AMBIORDER, ambiOrder);
    XmlElement* oscReceive = new XmlElement(XML_TAG_OSC_RECEIVE);
	oscReceive->setAttribute(XML_ATTRIBUTE_ENABLE, oscReceiveFlag);
	oscReceive->setAttribute(XML_ATTRIBUTE_PORT, oscReceivePort);
    oscReceive->setAttribute(XML_ATTRIBUTE_HANDLE_STANDARD_FORMAT, oscHandleStandardFormatFlag);
	XmlElement* customInputs = new XmlElement(XML_TAG_CUSTOM_OSC_INPUTS);
    for (auto i : customOscInput)
    {
        customInputs->addChildElement(i->getAsXmlElement(XML_TAG_CUSTOM_OSC_INPUT));
    }
    oscReceive->addChildElement(customInputs);
    element->addChildElement(oscReceive);
    
	XmlElement* oscSend = new XmlElement(XML_TAG_OSC_SEND);
	oscSend->setAttribute(XML_ATTRIBUTE_ENABLE, oscSendFlag);
	oscSend->setAttribute(XML_ATTRIBUTE_PORT, oscSendPort);
	oscSend->setAttribute(XML_ATTRIBUTE_HOST, oscSendTargetHost);
	oscSend->setAttribute(XML_ATTRIBUTE_INTERVAL, oscSendIntervalMs);
	element->addChildElement(oscSend);

	XmlElement* oscSendExt = new XmlElement(XML_TAG_OSC_SEND_EXT);
	oscSendExt->setAttribute(XML_ATTRIBUTE_ENABLE, oscSendExtMasterFlag);
	oscSendExt->setAttribute(XML_ATTRIBUTE_INTERVAL, oscSendExtIntervalMs);
    oscSendExt->setAttribute(XML_ATTRIBUTE_CONTINUOUS, oscSendExtContinuousFlag);
	XmlElement* oscSendExtXyzXml = oscSendExtXyz->getAsXmlElement(XML_TAG_OSC_SEND_EXT_XYZ);
	oscSendExt->addChildElement(oscSendExtXyzXml);
    XmlElement* oscSendExtAedXml = oscSendExtAed->getAsXmlElement(XML_TAG_OSC_SEND_EXT_AED);
	oscSendExt->addChildElement(oscSendExtAedXml);
    XmlElement* oscSendExtXyzIndexXml = oscSendExtXyzIndex->getAsXmlElement(XML_TAG_OSC_SEND_EXT_XYZ_INDEX);
    oscSendExt->addChildElement(oscSendExtXyzIndexXml);
    XmlElement* oscSendExtAedIndexXml = oscSendExtAedIndex->getAsXmlElement(XML_TAG_OSC_SEND_EXT_AED_INDEX);
    oscSendExt->addChildElement(oscSendExtAedIndexXml);
	XmlElement* customTargets = new XmlElement(XML_TAG_CUSTOM_OSC_TARGETS);
	for (auto target : customOscTargets)
	{
		customTargets->addChildElement(target->getAsXmlElement(XML_TAG_CUSTOM_OSC_TARGET));
	}
	oscSendExt->addChildElement(customTargets);
    element->addChildElement(oscSendExt);
    
    XmlElement* hideWarningsXml = new XmlElement(XML_TAG_OSC_HIDE_WARNINGS);
    hideWarningsXml->setAttribute(XML_ATTRIBUTE_ENABLE, hideWarnings);
    element->addChildElement(hideWarningsXml);
    
    XmlElement* animatorXml = new XmlElement(XML_TAG_ANIMATOR);
    animatorXml->setAttribute(XML_ATTRIBUTE_ENABLE, animatorSettings.enable);
    animatorXml->setAttribute(XML_ATTRIBUTE_AUTO_FOLLOW, animatorSettings.autoFollow);
    animatorXml->setAttribute(XML_ATTRIBUTE_DISPLAY_TIME_IN_SECONDS, animatorSettings.displayTimeInSeconds);
    animatorXml->setAttribute(XML_ATTRIBUTE_CONTROL_MODE, (int)animatorSettings.controlMode);
    element->addChildElement(animatorXml);
	
    XmlElement* distanceEncoding = new XmlElement(XML_TAG_DISTANCE_ENCODING);
    distanceEncoding->setAttribute(XML_ATTRIBUTE_ENABLE, distanceEncodingFlag);
    distanceEncodingParams.writeToXmlElement(distanceEncoding);
    element->addChildElement(distanceEncoding);

    XmlElement* blauertEncoding = new XmlElement(XML_TAG_BLAUERT_ENCODING);
    blauertEncoding->setAttribute(XML_ATTRIBUTE_BYPASS, bypassBlauertFlag);
    blauertEncoding->setAttribute(XML_ATTRIBUTE_INTENSITY, blauertIntensity);
    blauertEncoding->setAttribute(XML_ATTRIBUTE_HEIGHT_ONLY_MODE, blauertHeightOnlyMode);
    element->addChildElement(blauertEncoding);
    
    XmlElement* dopplerEncoding = new XmlElement(XML_TAG_DOPPLER_ENCODING);
    dopplerEncoding->setAttribute(XML_ATTRIBUTE_ENABLE, dopplerEncodingFlag);
    element->addChildElement(dopplerEncoding);
	
	return element;
}

void EncoderSettings::loadFromXml(XmlElement* element)
{
	if (element == nullptr)
		return;

    customOscTargets.clear();
    
    ambiOrder = element->getIntAttribute(XML_ATTRIBUTE_AMBIORDER, DEFAULT_AMBI_ORDER);
    
	XmlElement* oscReceive = element->getChildByName(XML_TAG_OSC_RECEIVE);
    if(oscReceive != nullptr)
    {
        oscReceiveFlag = oscReceive->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_RECEIVE_FLAG);
        oscReceivePort = oscReceive->getIntAttribute(XML_ATTRIBUTE_PORT, DEFAULT_RECEIVE_PORT);
        oscHandleStandardFormatFlag = oscReceive->getBoolAttribute(XML_ATTRIBUTE_HANDLE_STANDARD_FORMAT, DEFAULT_HANDLE_STANDARD_FORMAT_FLAG);
        XmlElement* customInputs = oscReceive->getChildByName(XML_TAG_CUSTOM_OSC_INPUTS);
        if (customInputs != nullptr)
        {
            XmlElement* i = customInputs->getChildByName(XML_TAG_CUSTOM_OSC_INPUT);
            while (i != nullptr)
            {
                customOscInput.add(new CustomOscInput(i));

                i = i->getNextElement();
            }
        }
    }
    
	XmlElement* oscSend = element->getChildByName(XML_TAG_OSC_SEND);
    if(oscSend != nullptr)
    {
        oscSendFlag = oscSend->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_SEND_FLAG);
        oscSendPort = oscSend->getIntAttribute(XML_ATTRIBUTE_PORT, DEFAULT_SEND_PORT);
        oscSendTargetHost = oscSend->getStringAttribute(XML_ATTRIBUTE_HOST, DEFAULT_SEND_HOST);
        oscSendIntervalMs = oscSend->getIntAttribute(XML_ATTRIBUTE_INTERVAL, DEFAULT_SEND_INTERVAL);
    }
    
	XmlElement* oscSendExt = element->getChildByName(XML_TAG_OSC_SEND_EXT);
	if (oscSendExt != nullptr)
	{
		oscSendExtMasterFlag = oscSendExt->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_SEND_EXT_MASTER_FLAG);
		oscSendExtIntervalMs = oscSendExt->getIntAttribute(XML_ATTRIBUTE_INTERVAL, DEFAULT_SEND_EXT_INTERVAL_MS);
        oscSendExtContinuousFlag = oscSendExt->getBoolAttribute(XML_ATTRIBUTE_CONTINUOUS, DEFAULT_SEND_EXT_CONTINUOUS_FLAG);
        
		XmlElement* oscSendExtXyzXml = oscSendExt->getChildByName(XML_TAG_OSC_SEND_EXT_XYZ);
		oscSendExtXyz.reset(new StandardOscTarget(oscSendExtXyzXml));
		
        XmlElement* oscSendExtAedXml = oscSendExt->getChildByName(XML_TAG_OSC_SEND_EXT_AED);
		oscSendExtAed.reset(new StandardOscTarget(oscSendExtAedXml));
        
        XmlElement* oscSendExtXyzIndexXml = oscSendExt->getChildByName(XML_TAG_OSC_SEND_EXT_XYZ_INDEX);
        oscSendExtXyzIndex.reset(new StandardOscTarget(oscSendExtXyzIndexXml));
        
        XmlElement* oscSendExtAedIndexXml = oscSendExt->getChildByName(XML_TAG_OSC_SEND_EXT_AED_INDEX);
        oscSendExtAedIndex.reset(new StandardOscTarget(oscSendExtAedIndexXml));
        
		XmlElement* customTargets = oscSendExt->getChildByName(XML_TAG_CUSTOM_OSC_TARGETS);
		if (customTargets != nullptr)
		{
			XmlElement* target = customTargets->getChildByName(XML_TAG_CUSTOM_OSC_TARGET);
			while (target != nullptr)
			{
				customOscTargets.add(new CustomOscTarget(target));

				target = target->getNextElement();
			}
		}
	}

    XmlElement* hideWarningsXml = element->getChildByName(XML_TAG_OSC_HIDE_WARNINGS);
    if(hideWarningsXml != nullptr)
    {
        hideWarnings = hideWarningsXml->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_HIDE_WARNINGS);
    }
    
    XmlElement* animatorXml = element->getChildByName(XML_TAG_ANIMATOR);
    if(animatorXml != nullptr)
    {
        animatorSettings.enable = animatorXml->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_ANIMATOR_ON);
        animatorSettings.autoFollow = animatorXml->getBoolAttribute(XML_ATTRIBUTE_AUTO_FOLLOW, DEFAULT_ANIMATOR_AUTOFOLLOW);
        animatorSettings.displayTimeInSeconds = animatorXml->getBoolAttribute(XML_ATTRIBUTE_DISPLAY_TIME_IN_SECONDS, DEFAULT_ANIMATOR_DISPLAY_TIME_IN_SECONDS);
        // Clamped, so a file written by a newer build can't select a mode this one doesn't have.
        animatorSettings.controlMode = (AnimatorControlMode)jlimit(0, (int)AnimatorControlMode::DuringClipsOnly,
            animatorXml->getIntAttribute(XML_ATTRIBUTE_CONTROL_MODE, (int)DEFAULT_ANIMATOR_CONTROL_MODE));
    }
    
    XmlElement* distanceEncoding = element->getChildByName(XML_TAG_DISTANCE_ENCODING);
    if (distanceEncoding != nullptr)
    {
        distanceEncodingFlag = distanceEncoding->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_DIST_ENC_FLAG);
        distanceEncodingParams.loadFromXmlElement(distanceEncoding);
    }

    XmlElement* blauertEncoding = element->getChildByName(XML_TAG_BLAUERT_ENCODING);
    if (blauertEncoding != nullptr)
    {
        bypassBlauertFlag = blauertEncoding->getBoolAttribute(XML_ATTRIBUTE_BYPASS, DEFAULT_BYPASS_BLAUERT_FLAG);
        blauertIntensity = blauertEncoding->getDoubleAttribute(XML_ATTRIBUTE_INTENSITY, DEFAULT_BLAUERT_INTENSITY);
        blauertHeightOnlyMode = blauertEncoding->getBoolAttribute(XML_ATTRIBUTE_HEIGHT_ONLY_MODE, DEFAULT_BLAUERT_HEIGHT_ONLY_MODE);
    }
    
    XmlElement* dopplerEncoding = element->getChildByName(XML_TAG_DOPPLER_ENCODING);
    if (dopplerEncoding != nullptr)
    {
        dopplerEncodingFlag = dopplerEncoding->getBoolAttribute(XML_ATTRIBUTE_ENABLE, DEFAULT_DOPPLER_ENC_FLAG);
    }
}

int EncoderSettings::getAmbiChannelCount() const
{
    return (ambiOrder + 1) * (ambiOrder + 1);
}
