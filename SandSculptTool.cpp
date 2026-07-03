/***********************************************************************
SandSculptTool - Tool class to raise or excavate virtual sand with a
pointing device. See SandSculptTool.h for design notes.
Copyright (c) 2026.

This file is part of the Augmented Reality Sandbox (SARndbox).

The Augmented Reality Sandbox is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Augmented Reality Sandbox is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License along
with the Augmented Reality Sandbox; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#include "SandSculptTool.h"

#include <Vrui/Vrui.h>
#include <Vrui/ToolManager.h>

#include "Sandbox.h"

/****************************************
Static elements of class SandSculptTool:
****************************************/

SandSculptToolFactory* SandSculptTool::factory=0;

/********************************
Methods of class SandSculptTool:
********************************/

SandSculptToolFactory* SandSculptTool::initClass(Vrui::ToolManager& toolManager)
	{
	/* Create the tool factory: */
	factory=new SandSculptToolFactory("SandSculptTool","Sculpt Sand",0,toolManager);

	/* Set up the tool class' input layout: */
	factory->setNumButtons(2);
	factory->setButtonFunction(0,"Raise Sand");
	factory->setButtonFunction(1,"Excavate Sand");

	/* Register and return the class: */
	toolManager.addClass(factory,Vrui::ToolManager::defaultToolFactoryDestructor);
	return factory;
	}

SandSculptTool::SandSculptTool(const Vrui::ToolFactory* factory,const Vrui::ToolInputAssignment& inputAssignment)
	:Vrui::Tool(factory,inputAssignment),
	 raising(false),digging(false)
	{
	}

SandSculptTool::~SandSculptTool(void)
	{
	}

const Vrui::ToolFactory* SandSculptTool::getFactory(void) const
	{
	return factory;
	}

void SandSculptTool::buttonCallback(int buttonSlotIndex,Vrui::InputDevice::ButtonCallbackData* cbData)
	{
	if(buttonSlotIndex==0)
		raising=cbData->newButtonState;
	else
		digging=cbData->newButtonState;
	}

void SandSculptTool::frame(void)
	{
	if(!raising&&!digging)
		return;

	/* Cast the pointing device's ray into model (camera) space: */
	Vrui::Ray ray=getButtonDeviceRay(0);
	ray.transform(Vrui::getInverseNavigationTransformation());
	if(ray.getDirection()==Vrui::Vector::zero)
		return;

	/* Apply the sculpt brush where the ray hits the base plane; the sign is
	   the net of both buttons (both pressed = no-op): */
	int sign=(raising?1:0)+(digging?-1:0);
	if(sign!=0)
		application->sculpt(ray,Vrui::getFrameTime(),sign);

	/* Keep sculpting while the button is held: */
	Vrui::scheduleUpdate(Vrui::getNextAnimationTime());
	}
