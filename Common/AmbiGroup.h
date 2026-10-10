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
#include "AmbiPoint.h"
#include "AmbiSource.h"

#define XML_TAG_SUBPOINTS "SubPoints"
#define XML_TAG_SUBPOINT "SubPoint"
#define XML_TAG_ROTATION "Rotation"
#define XML_TAG_STRETCH "Stretch"
#define XML_ATTRIBUTE_GROUP_ID "Id"
#define XML_ATTRIBUTE_ROTATION_Q0 "Q0"
#define XML_ATTRIBUTE_ROTATION_Q1 "Q1"
#define XML_ATTRIBUTE_ROTATION_Q2 "Q2"
#define XML_ATTRIBUTE_ROTATION_Q3 "Q3"
#define XML_ATTRIBUTE_FACTOR "Factor"

class AmbiGroup : public AmbiPoint
{
public:
	AmbiGroup(String _id, Point3D<double> _point, String _name, Colour _color, ScalingInfo* _pScaling) : AmbiPoint(_id, _point, _name, _color), pScalingInfo(_pScaling), rotationQuaternion(Quaternion<double>(0,0,0,1)), stretchFactor(1.0) {}
	AmbiGroup(XmlElement* _xmlElement, Array<AmbiPoint*>* _pSources, AudioParameterSet _audioParameterSet, ScalingInfo* _pScaling);
    virtual ~AmbiGroup() = default;

	float getDisplayScaler() override;
	XmlElement* getAsXmlElement(String tagName) override;
    void moveXYZ(double dx, double dy, double dz, bool moveSubElements, bool groupModeFlag);
    bool checkXYZ(Vector3D<double> v);
    bool checkAED(double a, double e, double d);
    void checkAndAdjustDeltaXYZ(Vector3D<double> v, Vector3D<double>* pDelta);
    void setXYZ(double newX, double newY, double newZ, bool moveSubElements, bool groupModeFlag);
    void setAED(double newA, double newE, double newD, bool moveSubElements, bool groupModeFlag);
    void setChildrenColor();
    void stretch(double stretchValue, bool groupModeFlag);
    
    void rotate(double angleAroundXAxis, double angleAroundYAxis, double angleAroundZAxis, bool groupModeFlag);
    void rotateAroundOrigin(double angleAroundXAxis, double angleAroundYAxis, double angleAroundZAxis, bool moveSubElements, bool groupModeFlag);

    ScalingInfo* pScalingInfo;
    
    bool allowMute() const override { return false; }
    bool allowSolo() const override { return false; }
    
    void addPointToGroup(AmbiPoint* pt);
    void removePointFromGroup(AmbiPoint* pt);
    int groupPointCount();
    void removeAllPoints();
    
    void setRotation(Quaternion<double> rotation, bool notify = true);
    void setStretch(double stretchFactor, bool notify = true);
    
    Quaternion<double> getRotation() const;
    double getStretch() const;
    
    void applyTransform(Vector3D<double>* pt);
    void applyInverseTransform(Vector3D<double>* pt);

    // Set while an Animator clip is driving the corresponding property of this group. While set,
    // host automation writes to that property are ignored - the Animator and the automation lane
    // both wrote the same destination with no arbitration, so an automated group simply ignored the
    // Animator.
    //
    // Three independent flags, because the three are driven by different clips: a movement clip
    // owns the position, an action clip owns rotation and/or stretch. Automating the stretch of a
    // group whose position the Animator drives therefore still works.
    //
    // Position is intercepted in AudioParameterFloatAmbi::setValue; rotation and stretch reach the
    // group through AudioParams::parameterValueChanged instead, so both paths check these.
    //
    // Atomic because the Animator sets them from the audio thread while the host may be writing
    // parameters from another.
    void setAnimatorOwnsPosition(bool shouldOwn) { animatorOwnsPosition.store(shouldOwn, std::memory_order_relaxed); }
    bool getAnimatorOwnsPosition() const { return animatorOwnsPosition.load(std::memory_order_relaxed); }

    void setAnimatorOwnsRotation(bool shouldOwn) { animatorOwnsRotation.store(shouldOwn, std::memory_order_relaxed); }
    bool getAnimatorOwnsRotation() const { return animatorOwnsRotation.load(std::memory_order_relaxed); }

    void setAnimatorOwnsStretch(bool shouldOwn) { animatorOwnsStretch.store(shouldOwn, std::memory_order_relaxed); }
    bool getAnimatorOwnsStretch() const { return animatorOwnsStretch.load(std::memory_order_relaxed); }

    
private:
    void compensateGroupPointMovement(Vector3D<double> originalVector);
    
private:
    std::atomic<bool> animatorOwnsPosition { false };
    std::atomic<bool> animatorOwnsRotation { false };
    std::atomic<bool> animatorOwnsStretch  { false };
    Array<AmbiPoint*> groupPoints;
    Quaternion<double> rotationQuaternion;
    Matrix3D<double> rotationMatrix;
    double stretchFactor;
};
