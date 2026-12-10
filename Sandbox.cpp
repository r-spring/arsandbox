/***********************************************************************
Sandbox - Vrui application to drive an augmented reality sandbox.
Copyright (c) 2012-2025 Oliver Kreylos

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

#include "Sandbox.h"

#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <algorithm>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstddef>
#include <string>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <Misc/SizedTypes.h>
#include <Misc/SelfDestructPointer.h>
#include <Misc/FixedArray.h>
#include <Misc/FunctionCalls.h>
#include <Misc/MessageLogger.h>
#include <Misc/StdError.h>
#include <Misc/FileNameExtensions.h>
#include <Misc/StandardValueCoders.h>
#include <Misc/ArrayValueCoders.h>
#include <Misc/ConfigurationFile.h>
#include <IO/File.h>
#include <IO/ValueSource.h>
#include <IO/OpenFile.h>
#include <Comm/OpenPipe.h>
#include <Math/Math.h>
#include <Math/Constants.h>
#include <Math/Interval.h>
#include <Math/MathValueCoders.h>
#include <Geometry/Point.h>
#include <Geometry/AffineCombiner.h>
#include <Geometry/HVector.h>
#include <Geometry/Plane.h>
#include <Geometry/LinearUnit.h>
#include <Geometry/GeometryValueCoders.h>
#include <Geometry/OutputOperators.h>
#include <GL/gl.h>
#include <GL/GLMaterialTemplates.h>
#include <GL/GLLightTracker.h>
#include <GL/GLFont.h>
#include <GL/GLLabel.h>
#include <GL/Extensions/GLARBShaderObjects.h>
#include <GL/Extensions/GLARBTextureRectangle.h>
#include <GL/Extensions/GLARBVertexProgram.h>
#include <GL/GLContextData.h>
#include <GL/GLGeometryWrappers.h>
#include <GL/GLTransformationWrappers.h>
#include <GLMotif/StyleSheet.h>
#include <GLMotif/WidgetManager.h>
#include <GLMotif/PopupMenu.h>
#include <GLMotif/Menu.h>
#include <GLMotif/PopupWindow.h>
#include <GLMotif/Margin.h>
#include <GLMotif/Label.h>
#include <GLMotif/TextField.h>
#include <Vrui/Vrui.h>
#include <Vrui/CoordinateManager.h>
#include <Vrui/Lightsource.h>
#include <Vrui/LightsourceManager.h>
#include <Vrui/ClipPlaneManager.h>
#include <Vrui/Viewer.h>
#include <Vrui/ToolManager.h>
#include <Vrui/DisplayState.h>
#include <Kinect/FileFrameSource.h>
#include <Kinect/MultiplexedFrameSource.h>
#include <Kinect/DirectFrameSource.h>
#include <Kinect/OpenDirectFrameSource.h>

#include "FrameFilter.h"
#include "TextureTracker.h"
#include "ElevationColorMap.h"
#include "DepthImageRenderer.h"
#include "WaterTable2.h"
#include "SurfaceRenderer.h"
#include "WaterRenderer.h"
#include "PropertyGridCreator.h"
#include "CrustField.h"
#include "ReactionField.h"
#include "PhysarumField.h"
#include "PhysarumSim.h" // Physarum::findBasins/Node/Basin, called directly below
#include "ShadertoyAdapter.h"
#include "NavField.h"
#include "AbyssGame.h"
#include "AbyssSpriteAtlas.h"
#include "SandSculptTool.h"
#include "HandExtractor.h"
#include "HandTracker.h"
#include "FistBumpDetector.h"
#include "Shockwave.h"
#include "RemoteServer.h"
#include "GlobalWaterTool.h"
#include "LocalWaterTool.h"

#include "Config.h"

#include <Realtime/Time.h>

namespace {

ShadertoyAdapter::BlendMode parseToyBlendMode(const std::string& value);
ShadertoyAdapter::MouseMode parseToyMouseMode(const std::string& value);
ShadertoyAdapter::ChannelSource parseToyChannelSource(const std::string& value);

}

/**********************************
Methods of class Sandbox::DataItem:
**********************************/

Sandbox::DataItem::DataItem(void)
	:waterTableTime(0.0)
	{
	/* Initialize all required extensions, will throw exceptions if any are unsupported: */
	GLARBShaderObjects::initExtension();
	GLARBTextureRectangle::initExtension();
	GLARBVertexProgram::initExtension();
	TextureTracker::initExtensions();
	}

Sandbox::DataItem::~DataItem(void)
	{
	}

/****************************************
Methods of class Sandbox::RenderSettings:
****************************************/

Sandbox::RenderSettings::RenderSettings(void)
	:fixProjectorView(false),projectorTransform(PTransform::identity),projectorTransformValid(false),
	 hillshade(false),surfaceMaterial(GLMaterial::Color(1.0f,1.0f,1.0f)),
	 elevationColorMap(0),
	 useContourLines(true),contourLineSpacing(2.0f),
	 renderWaterSurface(false),waterOpacity(2.0f),
	 surfaceRenderer(0),waterRenderer(0)
	{
	/* Load the default projector transformation: */
	loadProjectorTransform(CONFIG_DEFAULTPROJECTIONMATRIXFILENAME);
	}

Sandbox::RenderSettings::RenderSettings(const Sandbox::RenderSettings& source)
	:fixProjectorView(source.fixProjectorView),projectorTransform(source.projectorTransform),projectorTransformValid(source.projectorTransformValid),
	 hillshade(source.hillshade),surfaceMaterial(source.surfaceMaterial),
	 elevationColorMap(source.elevationColorMap!=0?new ElevationColorMap(*source.elevationColorMap):0),
	 useContourLines(source.useContourLines),contourLineSpacing(source.contourLineSpacing),
	 renderWaterSurface(source.renderWaterSurface),waterOpacity(source.waterOpacity),
	 surfaceRenderer(0),waterRenderer(0)
	{
	}

Sandbox::RenderSettings::~RenderSettings(void)
	{
	delete surfaceRenderer;
	delete waterRenderer;
	delete elevationColorMap;
	}

void Sandbox::RenderSettings::loadProjectorTransform(const char* projectorTransformName)
	{
	std::string fullProjectorTransformName;
	try
		{
		/* Open the projector transformation file: */
		if(projectorTransformName[0]=='/')
			{
			/* Use the absolute file name directly: */
			fullProjectorTransformName=projectorTransformName;
			}
		else
			{
			/* Assemble a file name relative to the configuration file directory: */
			fullProjectorTransformName=CONFIG_CONFIGDIR;
			fullProjectorTransformName.push_back('/');
			fullProjectorTransformName.append(projectorTransformName);
			}
		IO::FilePtr projectorTransformFile=IO::openFile(fullProjectorTransformName.c_str(),IO::File::ReadOnly);
		projectorTransformFile->setEndianness(Misc::LittleEndian);
		
		/* Read the projector transformation matrix from the binary file: */
		Misc::Float64 pt[16];
		projectorTransformFile->read(pt,16);
		projectorTransform=PTransform::fromRowMajor(pt);
		
		projectorTransformValid=true;
		}
	catch(const std::runtime_error& err)
		{
		/* Print an error message and disable calibrated projections: */
		std::cerr<<"Unable to load projector transformation from file "<<fullProjectorTransformName<<" due to exception "<<err.what()<<std::endl;
		projectorTransformValid=false;
		}
	}

void Sandbox::RenderSettings::loadHeightMap(const char* heightMapName)
	{
	try
		{
		/* Load the elevation color map of the given name: */
		ElevationColorMap* newElevationColorMap=new ElevationColorMap(heightMapName);
		
		/* Delete the previous elevation color map and assign the new one: */
		delete elevationColorMap;
		elevationColorMap=newElevationColorMap;
		}
	catch(const std::runtime_error& err)
		{
		std::cerr<<"Ignoring height map due to exception "<<err.what()<<std::endl;
		}
	}

/************************
Methods of class Sandbox:
************************/

void Sandbox::rawDepthFrameDispatcher(const Kinect::FrameBuffer& frameBuffer)
	{
	/* Pass the received frame to the frame filter and the hand extractor: */
	if(frameFilter!=0&&!pauseUpdates)
		frameFilter->receiveRawFrame(frameBuffer);
	if(handExtractor!=0)
		handExtractor->receiveRawFrame(frameBuffer);
	}

void Sandbox::receiveFilteredFrame(const Kinect::FrameBuffer& frameBuffer)
	{
	/* Put the new frame into the frame input buffer: */
	filteredFrames.postNewValue(frameBuffer);
	
	/* Wake up the foreground thread: */
	Vrui::requestUpdate();
	}

void Sandbox::renderRainDisk(const Point& center,Scalar radius,GLfloat strength) const
	{
	/* Create a local coordinate frame to render rain disks: */
	Vector x=waterTable->getBaseTransform().inverseTransform(Vector(1,0,0));
	Vector y=waterTable->getBaseTransform().inverseTransform(Vector(0,1,0));
	
	/* Set up a disk with smooth decay around the edge: */
	int numSegments=32;
	Scalar fudge=Math::sqrt(Math::sqr(waterTable->getCellSize()[0])+Math::sqr(waterTable->getCellSize()[1]))*Scalar(2);
	Scalar inner=Math::max(radius-fudge*Scalar(0.5),Scalar(0));
	Scalar outer=radius+fudge*Scalar(0.5);
	
	/* Render the inner disk: */
	glBegin(GL_POLYGON);
	glVertexAttrib1fARB(1,strength);
	for(int i=0;i<numSegments;++i)
		{
		Scalar angle=Scalar(2)*Math::Constants<Scalar>::pi*Scalar(i)/Scalar(numSegments);
		glVertex(center+x*(Math::cos(angle)*inner)+y*(Math::sin(angle)*inner));
		}
	glEnd();
	
	/* Render the smooth edge: */
	glBegin(GL_QUAD_STRIP);
	glVertexAttrib1fARB(1,0.0f);
	glVertex(center+x*outer);
	glVertexAttrib1fARB(1,strength);
	glVertex(center+x*inner);
	for(int i=1;i<numSegments;++i)
		{
		Scalar angle=Scalar(2)*Math::Constants<Scalar>::pi*Scalar(i)/Scalar(numSegments);
		Scalar c=Math::cos(angle);
		Scalar s=Math::sin(angle);
		glVertexAttrib1fARB(1,0.0f);
		glVertex(center+x*(c*outer)+y*(s*outer));
		glVertexAttrib1fARB(1,strength);
		glVertex(center+x*(c*inner)+y*(s*inner));
		}
	glVertexAttrib1fARB(1,0.0f);
	glVertex(center+x*outer);
	glVertexAttrib1fARB(1,strength);
	glVertex(center+x*inner);
	glEnd();
	}

void Sandbox::addWater(GLContextData& contextData) const
	{
	/* Check if the most recent rain object list is not empty: */
	if(handExtractor!=0&&!handExtractor->getLockedExtractedHands().empty())
		{
		/* Render all rain objects into the water table: */
		glPushAttrib(GL_ENABLE_BIT);
		glDisable(GL_CULL_FACE);
		
		for(HandExtractor::HandList::const_iterator hIt=handExtractor->getLockedExtractedHands().begin();hIt!=handExtractor->getLockedExtractedHands().end();++hIt)
			{
			/* Render a rain disk approximating the hand: */
			renderRainDisk(hIt->center,hIt->radius*Scalar(0.75),rainStrength/waterSpeed);
			}

		glPopAttrib();
		}
	}

void Sandbox::addShockwaveWater(GLContextData& contextData) const
	{
	if(shockwaveManager==0||waterTable==0||waterSpeed<=0.0)
		return;
	const std::vector<FistBump::Shockwave>& act=shockwaveManager->active();
	if(act.empty())
		return;
	double now=Vrui::getApplicationTime();
	glPushAttrib(GL_ENABLE_BIT);
	glDisable(GL_CULL_FACE);
	const WaterTable2::ONTransform& bt=waterTable->getBaseTransform();
	Vector x=bt.inverseTransform(Vector(1,0,0));
	Vector y=bt.inverseTransform(Vector(0,1,0));
	for(std::vector<FistBump::Shockwave>::const_iterator wIt=act.begin();wIt!=act.end();++wIt)
		{
		/* Visual-only rings (easter eggs) never inject water (product rule: the app never adds water by itself): */
		if(wIt->waterless)
			continue;
		double amp=wIt->amplitudeAt(now);
		if(amp<=0.0)
			continue;
		double r=wIt->radiusAt(now);
		double rInner=r-double(waveRingWidth);
		if(rInner<0.0)
			rInner=0.0;
		double rOuter=r+double(waveRingWidth);
		Point c=bt.inverseTransform(Point(wIt->origin.x,wIt->origin.y,0.0));
		GLfloat strength=GLfloat(amp*double(waveWaterStrength)/waterSpeed);
		glBegin(GL_QUAD_STRIP);
		for(int i=0;i<=32;++i)
			{
			Scalar angle=Scalar(2)*Math::Constants<Scalar>::pi*Scalar(i)/Scalar(32);
			Scalar ca=Math::cos(angle),sa=Math::sin(angle);
			glVertexAttrib1fARB(1,strength);
			glVertex(c+x*(ca*rOuter)+y*(sa*rOuter));
			glVertexAttrib1fARB(1,strength);
			glVertex(c+x*(ca*rInner)+y*(sa*rInner));
			}
		glEnd();
		}
	glPopAttrib();
	}

void Sandbox::addGlobalWater(GLContextData& contextData) const
	{
	/* Bail out if there is nothing to add or remove, or if the simulation is not running: */
	if(waterTable==0||waterSpeed<=0.0||globalWaterRate==0.0f)
		return;

	/* Render a single quad covering the entire water table domain into the water grid: */
	glPushAttrib(GL_ENABLE_BIT);
	glDisable(GL_CULL_FACE);

	/* The domain is expressed in upright elevation-map space; map its corners back into camera space: */
	const WaterTable2::ONTransform& bt=waterTable->getBaseTransform();
	const WaterTable2::Box& dom=waterTable->getDomain();

	/* Inject water uniformly at the per-step rate (same scaling by waterSpeed as rain/shockwave injection): */
	GLfloat strength=globalWaterRate/GLfloat(waterSpeed);
	glVertexAttrib1fARB(1,strength);

	glBegin(GL_QUADS);
	glVertex(bt.inverseTransform(Point(dom.min[0],dom.min[1],0.0)));
	glVertex(bt.inverseTransform(Point(dom.max[0],dom.min[1],0.0)));
	glVertex(bt.inverseTransform(Point(dom.max[0],dom.max[1],0.0)));
	glVertex(bt.inverseTransform(Point(dom.min[0],dom.max[1],0.0)));
	glEnd();

	glPopAttrib();
	}

void Sandbox::pauseUpdatesCallback(GLMotif::ToggleButton::ValueChangedCallbackData* cbData)
	{
	pauseUpdates=cbData->set;
	}

void Sandbox::loadGridPropertyFileCallback(GLMotif::FileSelectionDialog::OKCallbackData* cbData)
	{
	propertyGridCreator->loadGrid(cbData->getSelectedPath().c_str());
	}

void Sandbox::saveGridPropertyFileCallback(GLMotif::FileSelectionDialog::OKCallbackData* cbData)
	{
	propertyGridCreator->saveGrid(cbData->getSelectedPath().c_str());
	}

void Sandbox::showWaterControlDialogCallback(Misc::CallbackData* cbData)
	{
	Vrui::popupPrimaryWidget(waterControlDialog);
	}

void Sandbox::snowLineSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData)
	{
	waterTable->setSnowLine(GLfloat(cbData->value));
	}

void Sandbox::snowMeltSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData)
	{
	waterTable->setSnowMelt(GLfloat(cbData->value));
	}

void Sandbox::waterSpeedSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData)
	{
	waterSpeed=cbData->value;
	}

void Sandbox::waterMaxStepsSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData)
	{
	waterMaxSteps=int(Math::floor(cbData->value+0.5));
	}

void Sandbox::waterModeRadioBoxCallback(GLMotif::RadioBox::ValueChangedCallbackData* cbData)
	{
	switch(cbData->radioBox->getChildIndex(cbData->newSelectedToggle))
		{
		case 0:
			waterTable->setMode(WaterTable2::Traditional);
			break;
		
		case 1:
			waterTable->setMode(WaterTable2::Engineering);
			break;
		}
	}

void Sandbox::waterAttenuationSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData)
	{
	waterTable->setAttenuation(GLfloat(1.0-cbData->value));
	}

void Sandbox::waterRoughnessApplyCallback(Misc::CallbackData* cbData)
	{
	propertyGridCreator->setRoughness(GLfloat(waterRoughnessSlider->getValue()));
	}

void Sandbox::waterAbsorptionApplyCallback(Misc::CallbackData* cbData)
	{
	propertyGridCreator->setAbsorption(GLfloat(waterAbsorptionSlider->getValue()));
	}

GLMotif::PopupMenu* Sandbox::createMainMenu(void)
	{
	/* Create a popup shell to hold the main menu: */
	GLMotif::PopupMenu* mainMenuPopup=new GLMotif::PopupMenu("MainMenuPopup",Vrui::getWidgetManager());
	mainMenuPopup->setTitle("AR Sandbox");
	
	/* Create the main menu itself: */
	GLMotif::Menu* mainMenu=new GLMotif::Menu("MainMenu",mainMenuPopup,false);
	
	/* Create a button to pause topography updates: */
	pauseUpdatesToggle=new GLMotif::ToggleButton("PauseUpdatesToggle",mainMenu,"Pause Topography");
	pauseUpdatesToggle->setToggle(false);
	pauseUpdatesToggle->getValueChangedCallbacks().add(this,&Sandbox::pauseUpdatesCallback);
	
	if(waterTable!=0)
		{
		/* Create a button to show the water control dialog: */
		GLMotif::Button* showWaterControlDialogButton=new GLMotif::Button("ShowWaterControlDialogButton",mainMenu,"Show Water Simulation Control");
		showWaterControlDialogButton->getSelectCallbacks().add(this,&Sandbox::showWaterControlDialogCallback);
		
		/* Create buttons to load and save water simulation property grids: */
		GLMotif::Button* loadGridFileButton=new GLMotif::Button("LoadGridFileButton",mainMenu,"Load Grid Properties...");
		gridPropertyFileHelper.addLoadCallback(loadGridFileButton,Misc::createFunctionCall(this,&Sandbox::loadGridPropertyFileCallback));
		GLMotif::Button* saveGridFileButton=new GLMotif::Button("SaveGridFileButton",mainMenu,"Save Grid Properties...");
		gridPropertyFileHelper.addSaveCallback(saveGridFileButton,Misc::createFunctionCall(this,&Sandbox::saveGridPropertyFileCallback));
		}
	
	/* Finish building the main menu: */
	mainMenu->manageChild();
	
	return mainMenuPopup;
	}

GLMotif::PopupWindow* Sandbox::createWaterControlDialog(void)
	{
	const GLMotif::StyleSheet& ss=*Vrui::getUiStyleSheet();
	
	/* Create a popup window shell: */
	GLMotif::PopupWindow* waterControlDialogPopup=new GLMotif::PopupWindow("WaterControlDialogPopup",Vrui::getWidgetManager(),"Water Simulation Control");
	waterControlDialogPopup->setCloseButton(true);
	waterControlDialogPopup->setResizableFlags(true,false);
	waterControlDialogPopup->popDownOnClose();
	
	GLMotif::RowColumn* waterControlDialog=new GLMotif::RowColumn("WaterControlDialog",waterControlDialogPopup,false);
	waterControlDialog->setOrientation(GLMotif::RowColumn::VERTICAL);
	waterControlDialog->setPacking(GLMotif::RowColumn::PACK_TIGHT);
	waterControlDialog->setNumMinorWidgets(2);
	
	new GLMotif::Label("SnowLineLabel",waterControlDialog,"Snow Line");
	
	snowLineSlider=new GLMotif::TextFieldSlider("SnowLineSlider",waterControlDialog,8,ss.fontHeight*10.0f);
	snowLineSlider->getTextField()->setFieldWidth(7);
	snowLineSlider->getTextField()->setPrecision(2);
	snowLineSlider->getTextField()->setFloatFormat(GLMotif::TextField::FIXED);
	snowLineSlider->setValueRange(elevationRange.getMin(),elevationRange.getMax(),0.01);
	snowLineSlider->setValue(waterTable->getSnowLine());
	snowLineSlider->getValueChangedCallbacks().add(this,&Sandbox::snowLineSliderCallback);
	
	new GLMotif::Label("SnowMeltLabel",waterControlDialog,"Snow Melt");
	
	snowMeltSlider=new GLMotif::TextFieldSlider("SnowMeltSlider",waterControlDialog,8,ss.fontHeight*10.0f);
	snowMeltSlider->getTextField()->setFieldWidth(7);
	snowMeltSlider->getTextField()->setPrecision(2);
	snowMeltSlider->getTextField()->setFloatFormat(GLMotif::TextField::FIXED);
	
	double maxSnowMelt=Math::pow(10.0,Math::ceil(Math::log10(double(waterTable->getSnowMelt())))+1.0);
	snowMeltSlider->setValueRange(0.0,maxSnowMelt,maxSnowMelt/100.0);
	snowMeltSlider->getSlider()->addNotch(waterTable->getSnowMelt());
	snowMeltSlider->setValue(waterTable->getSnowMelt());
	snowMeltSlider->getValueChangedCallbacks().add(this,&Sandbox::snowMeltSliderCallback);
	
	new GLMotif::Label("WaterSpeedLabel",waterControlDialog,"Speed");
	
	waterSpeedSlider=new GLMotif::TextFieldSlider("WaterSpeedSlider",waterControlDialog,8,ss.fontHeight*10.0f);
	waterSpeedSlider->getTextField()->setFieldWidth(7);
	waterSpeedSlider->getTextField()->setPrecision(4);
	waterSpeedSlider->getTextField()->setFloatFormat(GLMotif::TextField::SMART);
	waterSpeedSlider->setSliderMapping(GLMotif::TextFieldSlider::EXP10);
	waterSpeedSlider->setValueRange(0.001,10.0,0.05);
	waterSpeedSlider->getSlider()->addNotch(0.0f);
	waterSpeedSlider->setValue(waterSpeed);
	waterSpeedSlider->getValueChangedCallbacks().add(this,&Sandbox::waterSpeedSliderCallback);
	
	new GLMotif::Label("WaterMaxStepsLabel",waterControlDialog,"Max Steps");
	
	waterMaxStepsSlider=new GLMotif::TextFieldSlider("WaterMaxStepsSlider",waterControlDialog,8,ss.fontHeight*10.0f);
	waterMaxStepsSlider->getTextField()->setFieldWidth(7);
	waterMaxStepsSlider->getTextField()->setPrecision(0);
	waterMaxStepsSlider->getTextField()->setFloatFormat(GLMotif::TextField::FIXED);
	waterMaxStepsSlider->setSliderMapping(GLMotif::TextFieldSlider::LINEAR);
	waterMaxStepsSlider->setValueType(GLMotif::TextFieldSlider::UINT);
	waterMaxStepsSlider->setValueRange(0,200,1);
	waterMaxStepsSlider->setValue(waterMaxSteps);
	waterMaxStepsSlider->getValueChangedCallbacks().add(this,&Sandbox::waterMaxStepsSliderCallback);
	
	new GLMotif::Label("FrameRateLabel",waterControlDialog,"Frame Rate");
	
	GLMotif::Margin* frameRateMargin=new GLMotif::Margin("FrameRateMargin",waterControlDialog,false);
	frameRateMargin->setAlignment(GLMotif::Alignment::LEFT);
	
	frameRateTextField=new GLMotif::TextField("FrameRateTextField",frameRateMargin,8);
	frameRateTextField->setFieldWidth(7);
	frameRateTextField->setPrecision(2);
	frameRateTextField->setFloatFormat(GLMotif::TextField::FIXED);
	frameRateTextField->setValue(0.0);
	
	frameRateMargin->manageChild();
	
	new GLMotif::Label("WaterModeLabel",waterControlDialog,"Water Mode");
	
	GLMotif::Margin* waterModeMargin=new GLMotif::Margin("WaterModeMargin",waterControlDialog,false);
	waterModeMargin->setAlignment(GLMotif::Alignment::LEFT);
	
	waterModeRadioBox=new GLMotif::RadioBox("WaterModeBox",waterModeMargin,false);
	waterModeRadioBox->setOrientation(GLMotif::RowColumn::HORIZONTAL);
	waterModeRadioBox->setPacking(GLMotif::RowColumn::PACK_TIGHT);
	waterModeRadioBox->setSelectionMode(GLMotif::RadioBox::ALWAYS_ONE);
	
	waterModeRadioBox->addToggle("Traditional");
	waterModeRadioBox->addToggle("Engineering");
	waterModeRadioBox->setSelectedToggle(waterTable->getMode()==WaterTable2::Engineering?1:0);
	
	waterModeRadioBox->getValueChangedCallbacks().add(this,&Sandbox::waterModeRadioBoxCallback);
	
	waterModeRadioBox->manageChild();
	
	waterModeMargin->manageChild();
	
	new GLMotif::Label("WaterAttenuationLabel",waterControlDialog,"Attenuation");
	
	waterAttenuationSlider=new GLMotif::TextFieldSlider("WaterAttenuationSlider",waterControlDialog,8,ss.fontHeight*10.0f);
	waterAttenuationSlider->getTextField()->setFieldWidth(7);
	waterAttenuationSlider->getTextField()->setPrecision(5);
	waterAttenuationSlider->getTextField()->setFloatFormat(GLMotif::TextField::SMART);
	waterAttenuationSlider->setSliderMapping(GLMotif::TextFieldSlider::EXP10);
	waterAttenuationSlider->setValueRange(0.001,1.0,0.01);
	waterAttenuationSlider->getSlider()->addNotch(Math::log10(1.0-double(waterTable->getAttenuation())));
	waterAttenuationSlider->setValue(1.0-double(waterTable->getAttenuation()));
	waterAttenuationSlider->getValueChangedCallbacks().add(this,&Sandbox::waterAttenuationSliderCallback);
	
	new GLMotif::Label("WaterRoughnessLabel",waterControlDialog,"Roughness");
	
	GLMotif::RowColumn* waterRoughnessBox=new GLMotif::RowColumn("WaterRoughnessBox",waterControlDialog,false);
	waterRoughnessBox->setOrientation(GLMotif::RowColumn::HORIZONTAL);
	waterRoughnessBox->setPacking(GLMotif::RowColumn::PACK_TIGHT);
	
	waterRoughnessSlider=new GLMotif::TextFieldSlider("WaterRoughnessSlider",waterRoughnessBox,8,ss.fontHeight*10.0f);
	waterRoughnessSlider->getTextField()->setFieldWidth(7);
	waterRoughnessSlider->getTextField()->setPrecision(3);
	waterRoughnessSlider->getTextField()->setFloatFormat(GLMotif::TextField::FIXED);
	waterRoughnessSlider->setSliderMapping(GLMotif::TextFieldSlider::LINEAR);
	waterRoughnessSlider->setValueRange(0.0,0.1,0.001);
	waterRoughnessSlider->setValue(double(propertyGridCreator->getRoughness()));
	
	waterRoughnessBox->setColumnWeight(0,1.0f);
	
	GLMotif::Button* waterRoughnessApplyButton=new GLMotif::Button("WaterRoughnessApplyButton",waterRoughnessBox,"Apply");
	waterRoughnessApplyButton->getSelectCallbacks().add(this,&Sandbox::waterRoughnessApplyCallback);
	
	waterRoughnessBox->setColumnWeight(1,0.0f);
	
	waterRoughnessBox->manageChild();
	
	new GLMotif::Label("WaterAbsorptionLabel",waterControlDialog,"Absorption");
	
	GLMotif::RowColumn* waterAbsorptionBox=new GLMotif::RowColumn("WaterAbsorptionBox",waterControlDialog,false);
	waterAbsorptionBox->setOrientation(GLMotif::RowColumn::HORIZONTAL);
	waterAbsorptionBox->setPacking(GLMotif::RowColumn::PACK_TIGHT);
	
	waterAbsorptionSlider=new GLMotif::TextFieldSlider("WaterAbsorptionSlider",waterAbsorptionBox,8,ss.fontHeight*10.0f);
	waterAbsorptionSlider->getTextField()->setFieldWidth(7);
	waterAbsorptionSlider->getTextField()->setPrecision(2);
	waterAbsorptionSlider->getTextField()->setFloatFormat(GLMotif::TextField::FIXED);
	waterAbsorptionSlider->setSliderMapping(GLMotif::TextFieldSlider::LINEAR);
	waterAbsorptionSlider->setValueRange(-1.0,1.0,0.01);
	waterAbsorptionSlider->getSlider()->addNotch(0.0);
	waterAbsorptionSlider->setValue(double(propertyGridCreator->getAbsorption()));
	
	waterAbsorptionBox->setColumnWeight(0,1.0f);
	
	GLMotif::Button* waterAbsorptionApplyButton=new GLMotif::Button("WaterAbsorptionApplyButton",waterAbsorptionBox,"Apply");
	waterAbsorptionApplyButton->getSelectCallbacks().add(this,&Sandbox::waterAbsorptionApplyCallback);
	
	waterAbsorptionBox->setColumnWeight(1,0.0f);
	
	waterAbsorptionBox->manageChild();
	
	waterControlDialog->manageChild();
	
	return waterControlDialogPopup;
	}

namespace {

/****************
Helper functions:
****************/

void printUsage(void)
	{
	std::cout<<"Usage: SARndbox [option 1] ... [option n]"<<std::endl;
	std::cout<<"  Options:"<<std::endl;
	std::cout<<"  -h"<<std::endl;
	std::cout<<"     Prints this help message"<<std::endl;
	std::cout<<"  -remote [<listening port ID>]"<<std::endl;
	std::cout<<"     Creates a data streaming server listening on TCP port <listening port ID>"<<std::endl;
	std::cout<<"     Default listening port ID: 26000"<<std::endl;
	std::cout<<"  -c <camera index>"<<std::endl;
	std::cout<<"     Selects the local 3D camera of the given index (0: first camera on USB bus)"<<std::endl;
	std::cout<<"     Default: 0"<<std::endl;
	std::cout<<"  -f <frame file name prefix>"<<std::endl;
	std::cout<<"     Reads a pre-recorded 3D video stream from a pair of color/depth files of"<<std::endl;
	std::cout<<"     the given file name prefix"<<std::endl;
	std::cout<<"  -s <scale factor>"<<std::endl;
	std::cout<<"     Scale factor from real sandbox to simulated terrain"<<std::endl;
	std::cout<<"     Default: 100.0 (1:100 scale, 1cm in sandbox is 1m in terrain"<<std::endl;
	std::cout<<"  -slf <sandbox layout file name>"<<std::endl;
	std::cout<<"     Loads the sandbox layout file of the given name"<<std::endl;
	std::cout<<"     Default: "<<CONFIG_CONFIGDIR<<'/'<<CONFIG_DEFAULTBOXLAYOUTFILENAME<<std::endl;
	std::cout<<"  -ctb"<<std::endl;
	std::cout<<"     Limits all rendering to the inside of the sand surface area defined in the"<<std::endl;
	std::cout<<"     sandbox layout file"<<std::endl;
	std::cout<<"  -er <min elevation> <max elevation>"<<std::endl;
	std::cout<<"     Sets the range of valid sand surface elevations relative to the ground"<<std::endl;
	std::cout<<"     plane in cm"<<std::endl;
	std::cout<<"     Default: Range of elevation color map"<<std::endl;
	std::cout<<"  -hmp <x> <y> <z> <offset>"<<std::endl;
	std::cout<<"     Sets an explicit base plane equation to use for height color mapping"<<std::endl;
	std::cout<<"  -nas <num averaging slots>"<<std::endl;
	std::cout<<"     Sets the number of averaging slots in the frame filter; latency is"<<std::endl;
	std::cout<<"     <num averaging slots> * 1/30 s"<<std::endl;
	std::cout<<"     Default: 30"<<std::endl;
	std::cout<<"  -sp <min num samples> <max variance>"<<std::endl;
	std::cout<<"     Sets the frame filter parameters minimum number of valid samples and"<<std::endl;
	std::cout<<"     maximum sample variance before convergence"<<std::endl;
	std::cout<<"     Default: 10 2"<<std::endl;
	std::cout<<"  -he <hysteresis envelope>"<<std::endl;
	std::cout<<"     Sets the size of the hysteresis envelope used for jitter removal"<<std::endl;
	std::cout<<"     Default: 0.1"<<std::endl;
	std::cout<<"  -wts <water grid width> <water grid height>"<<std::endl;
	std::cout<<"     Sets the width and height of the water flow simulation grid"<<std::endl;
	std::cout<<"     Default: 640 480"<<std::endl;
	std::cout<<"  -ws <water speed> <water max steps>"<<std::endl;
	std::cout<<"     Sets the relative speed of the water simulation and the maximum number of"<<std::endl;
	std::cout<<"     simulation steps per frame"<<std::endl;
	std::cout<<"     Default: 1.0 30"<<std::endl;
	std::cout<<"  -weng"<<std::endl;
	std::cout<<"     Sets the water simulation to engineering mode"<<std::endl;
	std::cout<<"  -wmts <water table minimum time step>"<<std::endl;
	std::cout<<"     Sets the minimum time step for water simulation to ensure frame rates at"<<std::endl;
	std::cout<<"     the cost of water simulation accuracy in high-flow regions"<<std::endl;
	std::cout<<"  -sl <snow line>"<<std::endl;
	std::cout<<"     Sets the elevation above which precipitation lands as snow instead of rain"<<std::endl;
	std::cout<<"     in cm"<<std::endl;
	std::cout<<"     Default: Top range of elevation color map"<<std::endl;
	std::cout<<"  -sm <snow melt rate>"<<std::endl;
	std::cout<<"     Sets the rate at which snow melts in cm/s"<<std::endl;
	std::cout<<"     Default: 0.0625 cm/s"<<std::endl;
	std::cout<<"  -hemd <hand extractor max depth diff>"<<std::endl;
	std::cout<<"     Sets the maximum blob depth difference for the hand extractor in depth units"<<std::endl;
	std::cout<<"     Default: 4 depth units (handMaxDepthDist in the configuration file)"<<std::endl;
	std::cout<<"  -rer <min rain elevation> <max rain elevation>"<<std::endl;
	std::cout<<"     Sets the elevation range of the rain cloud level relative to the ground"<<std::endl;
	std::cout<<"     plane in cm"<<std::endl;
	std::cout<<"     Default: Above range of elevation color map"<<std::endl;
	std::cout<<"  -rs <rain strength>"<<std::endl;
	std::cout<<"     Sets the strength of global or local rainfall in cm/s"<<std::endl;
	std::cout<<"     Default: 0.25"<<std::endl;
	std::cout<<"  -evr <evaporation rate>"<<std::endl;
	std::cout<<"     Water evaporation rate in cm/s"<<std::endl;
	std::cout<<"     Default: 0.0"<<std::endl;
	std::cout<<"  -wi <window index>"<<std::endl;
	std::cout<<"     Sets the zero-based index of the display window to which the following"<<std::endl;
	std::cout<<"     rendering settings are applied"<<std::endl;
	std::cout<<"     Default: 0"<<std::endl;
	std::cout<<"  -fpv [projector transform file name]"<<std::endl;
	std::cout<<"     Fixes the navigation transformation so that the 3D camera and projector are"<<std::endl;
	std::cout<<"     aligned, as defined by the projector transform file of the given name"<<std::endl;
	std::cout<<"     Default projector transform file name: "<<CONFIG_CONFIGDIR<<'/'<<CONFIG_DEFAULTPROJECTIONMATRIXFILENAME<<std::endl;
	std::cout<<"  -nhs"<<std::endl;
	std::cout<<"     Disables hill shading"<<std::endl;
	std::cout<<"  -uhs"<<std::endl;
	std::cout<<"     Enables hill shading"<<std::endl;
	std::cout<<"  -nhm"<<std::endl;
	std::cout<<"     Disables elevation color mapping"<<std::endl;
	std::cout<<"  -uhm [elevation color map file name]"<<std::endl;
	std::cout<<"     Enables elevation color mapping and loads the elevation color map from the"<<std::endl;
	std::cout<<"     file of the given name"<<std::endl;
	std::cout<<"     Default elevation color map file name: "<<CONFIG_CONFIGDIR<<'/'<<CONFIG_DEFAULTHEIGHTCOLORMAPFILENAME<<std::endl;
	std::cout<<"  -ncl"<<std::endl;
	std::cout<<"     Disables topographic contour lines"<<std::endl;
	std::cout<<"  -ucl [contour line spacing]"<<std::endl;
	std::cout<<"     Enables topographic contour lines and sets the elevation distance between"<<std::endl;
	std::cout<<"     adjacent contour lines to the given value in cm"<<std::endl;
	std::cout<<"     Default contour line spacing: 2.0"<<std::endl;
	std::cout<<"  -rws"<<std::endl;
	std::cout<<"     Renders water surface as geometric surface"<<std::endl;
	std::cout<<"  -rwt"<<std::endl;
	std::cout<<"     Renders water surface as texture"<<std::endl;
	std::cout<<"  -wo <water opacity>"<<std::endl;
	std::cout<<"     Sets the water depth at which water appears opaque in cm"<<std::endl;
	std::cout<<"     Default: 2.0"<<std::endl;
	std::cout<<"  -cp <control pipe name>"<<std::endl;
	std::cout<<"     Sets the name of a named POSIX pipe from which to read control commands"<<std::endl;
	std::cout<<std::endl;
	std::cout<<"  Units: All input parameters specified in cm apply to physical space, meaning"<<std::endl;
	std::cout<<"    they are unaffected by the overall sand box scale factor."<<std::endl;
	}

}

Sandbox::Sandbox(int& argc,char**& argv)
	:Vrui::Application(argc,argv),
	 remoteServer(0),
	 camera(0),pixelDepthCorrection(0),
	 frameFilter(0),pauseUpdates(false),
	 sculptHaveFrame(false),sculptScratchValid(false),sculptNonZero(false),
	 sculptVersion(0),sculptAppliedVersion(0),
	 sculptRawPerWorld(10.0),sculptPxPerWorld(5.0),sculptOffsetLimit(550.0),
	 sandBrushRadius(6.0),sandBrushRate(10.0),
	 depthImageRenderer(0),
	 worldLabelFont(0),worldLabel(0),worldLabelEndTime(0.0),worldLabelPaletteIndex(-1),
	 waterTable(0),
	 propertyGridCreator(0),
	 crustField(0),crustCmScale(1.0),
	 reactionField(0),physarumField(0),shadertoyAdapter(0),physarumPresetIndex(-1),physarumReadbackInterval(0.25),physarumSenseWeight(0.0),physarumNodeDepthThreshold(0.0),physarumNodeWaterAmplify(0.0),physarumNextNodeScanTime(0.0),physarumCrustSuppress(1.0),rdCmScale(1.0),rdAutoSeed(true),rdAutoSeedIntervalSec(12.0),rdLastAutoSeedTime(-1.0),
	 navField(0),abyssGame(0),abyssEnabled(false),abyssSeaLevel(0.0),abyssWhaleDraft(2.0),abyssCreatureSize(16.0f),
	 abyssSpriteAtlas(0),abyssSpritesEnabled(true),
	 worldAutoCycle(true),worldCycleIntervalSec(300.0),lastWorldCycleTime(0.0),worldCycleClockInitialized(false),worldColorCycleMaxSpeed(30.0f),worldColorCycleDecaySec(30.0f),
	 kbCycleOn(false),kbCycleSpeed(10.0f),
		 abyssBathymetry(0),abyssBathymetryReady(false),abyssBathymetryValid(false),abyssBathymetryPending(false),abyssNextTerrainTime(0.0),
		 rdPrevBathymetry(0),rdPrevBathySize(0),rdDisturbThreshold(2.0),rdTerrainAdapt(true),rdSquidWorm(false),rdWipeRadius(24.0f),rdSquidTargetIndex(-1),rdSquidTargetTime(0.0),rdSquidFocusX(0.0f),rdSquidFocusY(0.0f),rdSquidAnchorX(0.0f),rdSquidAnchorY(0.0f),rdSquidAnchorValid(false),rdSquidGrowthStrength(0.0f),
	 handExtractor(0),addWaterFunction(0),addWaterFunctionRegistered(false),
	 handTracker(0),fistBumpDetector(0),shockwaveManager(0),addShockwaveWaterFunction(0),addGlobalWaterFunction(0),fistBumpEnabled(false),handHalosEnabled(true),
	 heartsEnabled(true),heartsMinFists(4),heartsFistConfidence(0.55),heartsGroupRadius(14.0),heartsCenterRadius(25.0),heartsHoldSec(0.4),heartsCooldownSec(15.0),heartsDurationSec(12.0),heartsOpacity(0.9f),
	 heartsHoldStartTime(-1.0),heartsLastFireTime(-1.0e30),heartsRestoreTime(0.0),heartsSavedEnabled(false),heartsSavedOpacity(0.0f),
	 heartsMouseValid(false),heartsMouseX(0.0f),heartsMouseY(0.0f),waveRingWidth(3.0f),waveWaterStrength(0.0f),globalWaterRate(0.0f),
	 physarumBathymetry(0),physarumWaterLevel(0),physarumWaterDepth(0),crustBloomCPU(0),physarumBathymetryReady(false),physarumNextReadbackTime(0.0),physarumTerrainChanged(false),crustBloomNextReadTime(0.0),crustBloomReady(false),physarumTexStale(true),physarumUpload(false),
	 eggEngine(0),eggScanInterval(0.75),eggBathymetry(0),eggWaterLevel(0),eggWaterDepth(0),eggNextScanTime(0.0),eggGridsFresh(false),
	 eggVolcanoRevertTime(0.0),eggFlatRevertTime(0.0),eggKrakenDespawnTime(0.0),eggPulseNextTime(0.0),eggPulseCount(0),
	 eggPulseAx(0.0f),eggPulseAy(0.0f),eggPulseBx(0.0f),eggPulseBy(0.0f),
	 lastCrustBandCenter(0.0f),lastCrustBandWidth(0.0f),lastColorCycleOn(false),lastColorCycleSpeed(0.0f),
	 lastColorCycleOnBeforeEgg(false),lastColorCycleSpeedBeforeEgg(0.0f),eggPrevWhaleCount(0),
	 sun(0),
	 mainMenu(0),pauseUpdatesToggle(0),
	 gridPropertyFileHelper(Vrui::getWidgetManager(),"GridProperty.tiff",".tif;.tiff"),
	 waterControlDialog(0),
	 snowLineSlider(0),waterSpeedSlider(0),waterMaxStepsSlider(0),frameRateTextField(0),waterAttenuationSlider(0),
	 controlPipeFd(-1)
	{
	/* Read the sandbox's default configuration parameters: */
	std::string sandboxConfigFileName=CONFIG_CONFIGDIR;
	sandboxConfigFileName.push_back('/');
	sandboxConfigFileName.append(CONFIG_DEFAULTCONFIGFILENAME);
	Misc::ConfigurationFile sandboxConfigFile(sandboxConfigFileName.c_str());
	Misc::ConfigurationFileSection cfg=sandboxConfigFile.getSection("/SARndbox");
	unsigned int cameraIndex=cfg.retrieveValue<int>("./cameraIndex",0);
	std::string cameraConfiguration=cfg.retrieveString("./cameraConfiguration","Camera");
	double scale=cfg.retrieveValue<double>("./scaleFactor",100.0);
	std::string sandboxLayoutFileName=CONFIG_CONFIGDIR;
	sandboxLayoutFileName.push_back('/');
	sandboxLayoutFileName.append(CONFIG_DEFAULTBOXLAYOUTFILENAME);
	sandboxLayoutFileName=cfg.retrieveString("./sandboxLayoutFileName",sandboxLayoutFileName);
	bool clipToBox=cfg.retrieveValue<bool>("./clipToBox",false);
	elevationRange=cfg.retrieveValue<Math::Interval<double> >("./elevationRange",Math::Interval<double>(-1000.0,1000.0));
	bool haveHeightMapPlane=cfg.hasTag("./heightMapPlane");
	Plane heightMapPlane;
	if(haveHeightMapPlane)
		heightMapPlane=cfg.retrieveValue<Plane>("./heightMapPlane");
	unsigned int numAveragingSlots=cfg.retrieveValue<unsigned int>("./numAveragingSlots",30);
	unsigned int minNumSamples=cfg.retrieveValue<unsigned int>("./minNumSamples",10);
	unsigned int maxVariance=cfg.retrieveValue<unsigned int>("./maxVariance",2);
	float hysteresis=cfg.retrieveValue<float>("./hysteresis",0.1f);
	Size wtSize(640,480);
	cfg.updateValue("./waterTableSize",wtSize);
	waterSpeed=cfg.retrieveValue<double>("./waterSpeed",1.0);
	waterMaxSteps=cfg.retrieveValue<unsigned int>("./waterMaxSteps",30U);
	float waterMinTimeStep=cfg.retrieveValue<float>("./waterMinTimeStep",0.0f);
	bool waterAmortizeCfl=cfg.retrieveValue<bool>("./waterAmortizeCfl",true);
	bool waterEdgeWalls=cfg.retrieveValue<bool>("./waterEdgeWalls",false);
	Math::Interval<double> rainElevationRange=cfg.retrieveValue<Math::Interval<double> >("./rainElevationRange",Math::Interval<double>(-1000.0,1000.0));
	rainStrength=cfg.retrieveValue<GLfloat>("./rainStrength",0.25f);
	globalWaterAddRate=cfg.retrieveValue<GLfloat>("./globalWaterAddRate",0.25f);
	globalWaterDrainRate=cfg.retrieveValue<GLfloat>("./globalWaterDrainRate",2.0f);
	double snowLine=cfg.retrieveValue<double>("./snowLine",1000.0);
	double snowMelt=cfg.retrieveValue<double>("./snowMelt",0.0625);
	double evaporationRate=cfg.retrieveValue<double>("./evaporationRate",0.0);
	double waterRoughness=cfg.retrieveValue<double>("./waterRoughness",0.0);
	double waterAbsorption=cfg.retrieveValue<double>("./waterAbsorption",0.0);
	ShadertoyAdapter::Config toyCfg;
	toyCfg.enabled=cfg.retrieveValue<bool>("./shadertoyEnabled",false);
	toyCfg.shaderName=cfg.retrieveString("./shadertoyShader","Template");
	toyCfg.width=cfg.retrieveValue<unsigned int>("./shadertoyWidth",640U);
	toyCfg.height=cfg.retrieveValue<unsigned int>("./shadertoyHeight",480U);
	toyCfg.opacity=cfg.retrieveValue<float>("./shadertoyOpacity",0.65f);
	toyCfg.blendMode=parseToyBlendMode(cfg.retrieveString("./shadertoyBlend","screen"));
	toyCfg.mouseMode=parseToyMouseMode(cfg.retrieveString("./shadertoyMouse","center"));
	toyCfg.channels[0]=parseToyChannelSource(cfg.retrieveString("./shadertoyChannel0","noise"));
	toyCfg.channels[1]=parseToyChannelSource(cfg.retrieveString("./shadertoyChannel1","bathymetry"));
	toyCfg.channels[2]=parseToyChannelSource(cfg.retrieveString("./shadertoyChannel2","none"));
	toyCfg.channels[3]=parseToyChannelSource(cfg.retrieveString("./shadertoyChannel3","none"));
	/* Config keys retained for the handoff block; this adapter version has no mask setter/state. */
	(void)cfg.retrieveValue<float>("./shadertoyMaskLow",0.0f);
	(void)cfg.retrieveValue<float>("./shadertoyMaskHigh",1.0f);
	toyCfg.renderEveryN=cfg.retrieveValue<unsigned int>("./shadertoyEvery",1U);
	if(toyCfg.renderEveryN<1U)
		toyCfg.renderEveryN=1U;
	else if(toyCfg.renderEveryN>30U)
		toyCfg.renderEveryN=30U;
	toyCfg.elevMin=cfg.retrieveValue<float>("./shadertoyElevMin",-10.0f);
	toyCfg.elevMax=cfg.retrieveValue<float>("./shadertoyElevMax",15.0f);
	toyCfg.waterMaxDepth=cfg.retrieveValue<float>("./shadertoyWaterMaxDepth",1.0f);
	toyCfg.waterFlowScale=cfg.retrieveValue<float>("./shadertoyWaterFlowScale",1.0f);
	float demDistScale=cfg.retrieveValue<float>("./demDistScale",1.0f);
	fistBumpEnabled=cfg.retrieveValue<bool>("./fistBumpEnabled",true);
	handHalosEnabled=cfg.retrieveValue<bool>("./handHalos",true);
	heartsEnabled=cfg.retrieveValue<bool>("./heartsEnabled",true);
	heartsMinFists=cfg.retrieveValue<int>("./heartsMinFists",4);
	heartsFistConfidence=cfg.retrieveValue<double>("./heartsFistConfidence",0.55);
	heartsGroupRadius=cfg.retrieveValue<double>("./heartsGroupRadius",14.0);
	heartsCenterRadius=cfg.retrieveValue<double>("./heartsCenterRadius",25.0);
	heartsHoldSec=cfg.retrieveValue<double>("./heartsHoldSec",0.4);
	heartsCooldownSec=cfg.retrieveValue<double>("./heartsCooldownSec",15.0);
	heartsDurationSec=cfg.retrieveValue<double>("./heartsDurationSec",12.0);
	heartsOpacity=cfg.retrieveValue<float>("./heartsOpacity",0.9f);
	int fistMaxFingers=cfg.retrieveValue<int>("./fistMaxFingers",1);
	double fistHandMatchDist=cfg.retrieveValue<double>("./fistHandMatchDist",8.0);
	double fistMinConfidence=cfg.retrieveValue<double>("./fistMinConfidence",0.5);
	double fistMinClosingSpeed=cfg.retrieveValue<double>("./fistMinClosingSpeed",25.0);
	double fistContactDistFactor=cfg.retrieveValue<double>("./fistContactDistFactor",1.1);
	double fistCooldown=cfg.retrieveValue<double>("./fistCooldown",1.0);
	double fistCooldownRadius=cfg.retrieveValue<double>("./fistCooldownRadius",10.0);
	double fistMaxStrengthSpeed=cfg.retrieveValue<double>("./fistMaxStrengthSpeed",120.0);
	unsigned int handMaxFgDepth=cfg.retrieveValue<unsigned int>("./handMaxFgDepth",0U);
	unsigned int handMinBlobSize=cfg.retrieveValue<unsigned int>("./handMinBlobSize",700U);
	unsigned int handMaxBlobSize=cfg.retrieveValue<unsigned int>("./handMaxBlobSize",20000U);
	unsigned int handMaxDepthDist=cfg.retrieveValue<unsigned int>("./handMaxDepthDist",4U);
	float handFistRoundness=cfg.retrieveValue<float>("./handFistRoundness",0.7f);
	unsigned int handFistMinArea=cfg.retrieveValue<unsigned int>("./handFistMinArea",700U);
	unsigned int handFistMaxArea=cfg.retrieveValue<unsigned int>("./handFistMaxArea",20000U);
	double waveSpeed=cfg.retrieveValue<double>("./waveSpeed",30.0);
	double waveMaxRadius=cfg.retrieveValue<double>("./waveMaxRadius",50.0);
	waveRingWidth=cfg.retrieveValue<GLfloat>("./waveRingWidth",3.0f);
	double waveLifetime=cfg.retrieveValue<double>("./waveLifetime",2.0);
	double waveBaseAmplitude=cfg.retrieveValue<double>("./waveBaseAmplitude",1.0);
	int waveMaxActive=cfg.retrieveValue<int>("./waveMaxActive",8);
	Misc::FixedArray<GLfloat,3> waveColor;
	waveColor[0]=0.3f;
	waveColor[1]=0.6f;
	waveColor[2]=1.0f;
	waveColor=cfg.retrieveValue<Misc::FixedArray<GLfloat,3> >("./waveColor",waveColor);
	/* Crust bloom ("sparkling crustaceans") parameters (cm/sec values are scaled by the sandbox scale factor below): */
	bool crustEnabled=cfg.retrieveValue<bool>("./crustEnabled",true);
	bool haveCrustBandCenter=cfg.hasTag("./crustBandCenter");
	double crustBandCenter=cfg.retrieveValue<double>("./crustBandCenter",0.0);
	double crustBandWidth=cfg.retrieveValue<double>("./crustBandWidth",12.0);
	double crustBloomTime=cfg.retrieveValue<double>("./crustBloomTime",4.0);
	double crustDisturbThreshold=cfg.retrieveValue<double>("./crustDisturbThreshold",0.3);
	double crustSlimeSuppress=cfg.retrieveValue<double>("./crustSlimeSuppress",1.5);
	/* Gray-Scott reaction-diffusion overlay parameters: */
	bool rdEnabled=cfg.retrieveValue<bool>("./rdEnabled",true);
	double rdDisturbThresholdCm=cfg.retrieveValue<double>("./rdDisturbThreshold",2.0);
	rdTerrainAdapt=cfg.retrieveValue<bool>("./rdTerrainAdapt",true);
	rdSquidWorm=cfg.retrieveValue<bool>("./rdSquidWorm",false);
	double rdWipeRadiusCells=cfg.retrieveValue<double>("./rdWipeRadius",24.0);
	unsigned int rdStepsPerFrame=cfg.retrieveValue<unsigned int>("./rdStepsPerFrame",10);
	/* Elevation band (cm) the pattern regimes are spread across — this should
	   bracket the TERRAIN the sand/scene actually spans, not the full valid
	   elevation range, or every height ends up in the same middle regime: */
	double rdElevMinCm=cfg.retrieveValue<double>("./rdElevMin",-5.0);
	double rdElevMaxCm=cfg.retrieveValue<double>("./rdElevMax",20.0);
	/* Physarum living-network overlay parameters: */
	bool physarumEnabled=cfg.retrieveValue<bool>("./physarumEnabled",true);
	unsigned int physarumAgents=cfg.retrieveValue<unsigned int>("./physarumAgents",80000);
	double physarumElevMinCm=cfg.retrieveValue<double>("./physarumElevMin",-1.0);
	double physarumElevMaxCm=cfg.retrieveValue<double>("./physarumElevMax",20.0);
	double physarumWetDepthCm=cfg.retrieveValue<double>("./physarumWetDepthThreshold",2.0);
	double physarumNodeDepthCm=cfg.retrieveValue<double>("./physarumNodeDepthThreshold",3.0);
	double physarumNodeWaterAmplifyCfg=cfg.retrieveValue<double>("./physarumNodeWaterAmplify",2.0);
	int physarumMaxNodes=cfg.retrieveValue<int>("./physarumMaxNodes",16);
	double physarumDecay=cfg.retrieveValue<double>("./physarumDecay",0.5);
	double physarumDiffuse=cfg.retrieveValue<double>("./physarumDiffuse",0.6);
	double physarumSlopeCost=cfg.retrieveValue<double>("./physarumSlopeCost",4.0);
	double physarumAgeGrowRate=cfg.retrieveValue<double>("./physarumAgeGrowRate",0.5);
	double physarumAgeDecayRate=cfg.retrieveValue<double>("./physarumAgeDecayRate",0.25);
	physarumReadbackInterval=cfg.retrieveValue<double>("./physarumWaterReadbackInterval",0.25);
	physarumCrustSuppress=cfg.retrieveValue<double>("./physarumCrustSuppress",1.0);
	physarumCrustSuppress=cfg.retrieveValue<double>("./crustSuppress",physarumCrustSuppress);
	/* Easter-egg trigger watcher configuration (off by default; the engine is only
	   constructed below when eggsEnabled && the water simulation exists): */
	bool eggsEnabled=cfg.retrieveValue<bool>("./eggsEnabled",false);
	eggScanInterval=cfg.retrieveValue<double>("./eggScanInterval",0.75);
	Eggs::EggEngineConfig eggCfg;
	eggCfg.crater.rimRadiusCells=cfg.retrieveValue<int>("./eggCraterRimRadius",6);
	eggCfg.crater.minDepth=GLfloat(cfg.retrieveValue<double>("./eggCraterMinDepth",1.5));
	eggCfg.crater.minRelief=GLfloat(cfg.retrieveValue<double>("./eggCraterMinRelief",2.0));
	eggCfg.deepDigThreshold=GLfloat(cfg.retrieveValue<double>("./eggDeepDigThreshold",-8.0));
	eggCfg.flatHold=cfg.retrieveValue<double>("./eggFlatHold",8.0);
	eggCfg.twins.peakBorderMarginCells=cfg.retrieveValue<int>("./eggPeakBorderMargin",12);
	/* Auto-seeding so an unattended festival loop never sits blank: drop a
	   handful of seeds at startup, then add one ambient seed every interval so
	   long loops keep regenerating as the pattern settles/decays. This seeds
	   the REACTION field only — it never adds water. */
	rdAutoSeed=cfg.retrieveValue<bool>("./rdAutoSeed",true);
	int rdAutoSeedCount=cfg.retrieveValue<int>("./rdAutoSeedCount",5);
	rdAutoSeedIntervalSec=cfg.retrieveValue<double>("./rdAutoSeedIntervalSec",12.0);
	/* Abyss whale-vs-kraken game parameters (cm values are scaled by the sandbox scale factor below): */
	abyssEnabled=cfg.retrieveValue<bool>("./abyssGame",false);
	double abyssSeaLevelCm=cfg.retrieveValue<double>("./abyssSeaLevel",0.0);
	double abyssWhaleDraftCm=cfg.retrieveValue<double>("./abyssWhaleDraft",2.0);
	/* Forced non-navigable rim (nav cells, on a 128x96 grid) that keeps whales and
	   squids inside the box no matter how deep the terrain runs out to the edge: */
	int abyssBorderCells=cfg.retrieveValue<int>("./abyssBorderCells",6);
	int abyssNumWhales=cfg.retrieveValue<int>("./abyssNumWhales",1);
	int abyssNumKrakens=cfg.retrieveValue<int>("./abyssNumKrakens",1);
	abyssCreatureSize=cfg.retrieveValue<GLfloat>("./abyssCreatureSize",16.0f);
	double squidDepthThresholdCm=cfg.retrieveValue<double>("./squidDepthThreshold",-12.0);
	int cellsPerSquidCfg=cfg.retrieveValue<int>("./cellsPerSquid",24);
	int maxSquidsCfg=cfg.retrieveValue<int>("./maxSquids",5);
	double squidAreaPerSquidCm2=cfg.retrieveValue<double>("./squidAreaPerSquidCm2",3.0);
	double huntIntervalMinS=cfg.retrieveValue<double>("./huntIntervalMin",120.0);
	double huntIntervalMaxS=cfg.retrieveValue<double>("./huntIntervalMax",180.0);
	double squidRespawnMinS=cfg.retrieveValue<double>("./squidRespawnMin",120.0);
	double squidRespawnMaxS=cfg.retrieveValue<double>("./squidRespawnMax",180.0);
	double huntEscapeChanceCfg=cfg.retrieveValue<double>("./huntEscapeChance",0.0);
	/* Shell commands run by the world-switching key events (relative to the CWD the app was launched from): */
	worldNextCommand=cfg.retrieveString("./worldNextCommand","bin/next-world.sh");
	worldPrevCommand=cfg.retrieveString("./worldPrevCommand","bin/previous-world.sh");
	/* World auto-cycle: rotate through the curated worlds on a timer; a manual switch resets the clock so it never fires right after: */
	worldAutoCycle=cfg.retrieveValue<bool>("./worldAutoCycle",true);
	worldCycleIntervalSec=cfg.retrieveValue<double>("./worldCycleIntervalSec",300.0);
	worldColorCycleMaxSpeed=cfg.retrieveValue<float>("./worldColorCycleMaxSpeed",30.0f);
	worldColorCycleDecaySec=cfg.retrieveValue<float>("./worldColorCycleDecaySec",30.0f);
	/* Mouse sand-sculpting brush (cm values scaled by the sandbox scale factor below): */
	sandBrushRadius=cfg.retrieveValue<double>("./sandBrushRadius",6.0);
	sandBrushRate=cfg.retrieveValue<double>("./sandBrushRate",10.0);
	std::string controlPipeName=cfg.retrieveString("./controlPipeName","");
	
	/* Process command line parameters: */
	bool printHelp=false;
	const char* frameFilePrefix=0;
	const char* kinectServerName=0;
	bool useRemoteServer=false;
	int remoteServerPortId=26000;
	bool engineering=false;
	int windowIndex=0;
	renderSettings.push_back(RenderSettings());
	for(int i=1;i<argc;++i)
		{
		auto nextArg=[&](const char* opt)->const char*
			{
			if(i+1>=argc)
				throw Misc::makeStdErr(__PRETTY_FUNCTION__,"missing argument for command line option %s",opt);
			return argv[++i];
			};
		if(argv[i][0]=='-')
			{
			if(strcasecmp(argv[i]+1,"h")==0)
				printHelp=true;
			else if(strcasecmp(argv[i]+1,"remote")==0)
				{
				/* Check if there is an optional port number: */
				if(i+1<argc&&argv[i+1][0]>='0'&&argv[i+1][0]<='9')
					{
					remoteServerPortId=atoi(nextArg("-remote"));
					}
				
				useRemoteServer=true;
				}
			else if(strcasecmp(argv[i]+1,"c")==0)
				{
				cameraIndex=atoi(nextArg("-c"));
				}
			else if(strcasecmp(argv[i]+1,"f")==0)
				{
				frameFilePrefix=nextArg("-f");
				}
			else if(strcasecmp(argv[i]+1,"p")==0)
				{
				kinectServerName=nextArg("-p");
				}
			else if(strcasecmp(argv[i]+1,"s")==0)
				{
				scale=atof(nextArg("-s"));
				}
			else if(strcasecmp(argv[i]+1,"slf")==0)
				{
				sandboxLayoutFileName=nextArg("-slf");
				}
			else if(strcasecmp(argv[i]+1,"ctb")==0)
				{
				clipToBox=true;
				}
			else if(strcasecmp(argv[i]+1,"er")==0)
				{
				double elevationMin=atof(nextArg("-er"));
				double elevationMax=atof(nextArg("-er"));
				elevationRange=Math::Interval<double>(elevationMin,elevationMax);
				}
			else if(strcasecmp(argv[i]+1,"hmp")==0)
				{
				/* Read height mapping plane coefficients: */
				haveHeightMapPlane=true;
				double hmp[4];
				for(int j=0;j<4;++j)
					{
					hmp[j]=atof(nextArg("-hmp"));
					}
				heightMapPlane=Plane(Plane::Vector(hmp),hmp[3]);
				heightMapPlane.normalize();
				}
			else if(strcasecmp(argv[i]+1,"nas")==0)
				{
				numAveragingSlots=atoi(nextArg("-nas"));
				}
			else if(strcasecmp(argv[i]+1,"sp")==0)
				{
				minNumSamples=atoi(nextArg("-sp"));
				maxVariance=atoi(nextArg("-sp"));
				}
			else if(strcasecmp(argv[i]+1,"he")==0)
				{
				hysteresis=float(atof(nextArg("-he")));
				}
			else if(strcasecmp(argv[i]+1,"wts")==0)
				{
				for(int j=0;j<2;++j)
					{
					wtSize[j]=(unsigned int)(atoi(nextArg("-wts")));
					}
				}
			else if(strcasecmp(argv[i]+1,"ws")==0)
				{
				waterSpeed=atof(nextArg("-ws"));
				waterMaxSteps=atoi(nextArg("-ws"));
				}
			else if(strcasecmp(argv[i]+1,"wmts")==0)
				{
				waterMinTimeStep=atof(nextArg("-wmts"));
				}
			else if(strcasecmp(argv[i]+1,"weng")==0)
				{
				engineering=true;
				}
			else if(strcasecmp(argv[i]+1,"hemd")==0)
				{
				handMaxDepthDist=(unsigned int)atoi(nextArg("-hemd"));
				}
			else if(strcasecmp(argv[i]+1,"rer")==0)
				{
				double rainElevationMin=atof(nextArg("-rer"));
				double rainElevationMax=atof(nextArg("-rer"));
				rainElevationRange=Math::Interval<double>(rainElevationMin,rainElevationMax);
				}
			else if(strcasecmp(argv[i]+1,"rs")==0)
				{
				rainStrength=GLfloat(atof(nextArg("-rs")));
				}
			else if(strcasecmp(argv[i]+1,"sl")==0)
				{
				snowLine=atof(nextArg("-sl"));
				}
			else if(strcasecmp(argv[i]+1,"sm")==0)
				{
				snowMelt=atof(nextArg("-sm"));
				}
			else if(strcasecmp(argv[i]+1,"evr")==0)
				{
				evaporationRate=atof(nextArg("-evr"));
				}
			else if(strcasecmp(argv[i]+1,"wi")==0)
				{
				windowIndex=atoi(nextArg("-wi"));
				
				/* Extend the list of render settings if an index beyond the end is selected: */
				while(int(renderSettings.size())<=windowIndex)
					renderSettings.push_back(renderSettings.back());
				
				/* Disable fixed projector view on the new render settings: */
				renderSettings.back().fixProjectorView=false;
				}
			else if(strcasecmp(argv[i]+1,"fpv")==0)
				{
				renderSettings.back().fixProjectorView=true;
				if(i+1<argc&&argv[i+1][0]!='-')
					{
					/* Load the projector transformation file specified in the next argument: */
					renderSettings.back().loadProjectorTransform(nextArg("-fpv"));
					}
				}
			else if(strcasecmp(argv[i]+1,"nhs")==0)
				renderSettings.back().hillshade=false;
			else if(strcasecmp(argv[i]+1,"uhs")==0)
				renderSettings.back().hillshade=true;
			else if(strcasecmp(argv[i]+1,"nhm")==0)
				{
				delete renderSettings.back().elevationColorMap;
				renderSettings.back().elevationColorMap=0;
				}
			else if(strcasecmp(argv[i]+1,"uhm")==0)
				{
				if(i+1<argc&&argv[i+1][0]!='-')
					{
					/* Load the height color map file specified in the next argument: */
					renderSettings.back().loadHeightMap(nextArg("-uhm"));
					}
				else
					{
					/* Load the default height color map: */
					renderSettings.back().loadHeightMap(CONFIG_DEFAULTHEIGHTCOLORMAPFILENAME);
					}
				}
			else if(strcasecmp(argv[i]+1,"ncl")==0)
				renderSettings.back().useContourLines=false;
			else if(strcasecmp(argv[i]+1,"ucl")==0)
				{
				renderSettings.back().useContourLines=true;
				if(i+1<argc&&argv[i+1][0]!='-')
					{
					/* Read the contour line spacing: */
					renderSettings.back().contourLineSpacing=GLfloat(atof(nextArg("-ucl")));
					}
				}
			else if(strcasecmp(argv[i]+1,"rws")==0)
				renderSettings.back().renderWaterSurface=true;
			else if(strcasecmp(argv[i]+1,"rwt")==0)
				renderSettings.back().renderWaterSurface=false;
			else if(strcasecmp(argv[i]+1,"wo")==0)
				{
				renderSettings.back().waterOpacity=GLfloat(atof(nextArg("-wo")));
				}
			else if(strcasecmp(argv[i]+1,"cp")==0)
				{
				controlPipeName=nextArg("-cp");
				}
			else
				std::cerr<<"Ignoring unrecognized command line switch "<<argv[i]<<std::endl;
			}
		}
	
	/* Print usage help if requested: */
	if(printHelp)
		printUsage();
	
	if(frameFilePrefix!=0)
		{
		/* Open the selected pre-recorded 3D video files: */
		std::string colorFileName=frameFilePrefix;
		colorFileName.append(".color");
		std::string depthFileName=frameFilePrefix;
		depthFileName.append(".depth");
		camera=new Kinect::FileFrameSource(IO::openFile(colorFileName.c_str()),IO::openFile(depthFileName.c_str()));
		}
	else if(kinectServerName!=0)
		{
		/* Split the server name into host name and port: */
		const char* colonPtr=0;
		for(const char* snPtr=kinectServerName;*snPtr!='\0';++snPtr)
			if(*snPtr==':')
				colonPtr=snPtr;
		std::string hostName;
		int port;
		if(colonPtr!=0)
			{
			/* Extract host name and port: */
			hostName=std::string(kinectServerName,colonPtr);
			port=atoi(colonPtr+1);
			}
		else
			{
			/* Use complete host name and default port: */
			hostName=kinectServerName;
			port=26000;
			}
		
		/* Open a multiplexed frame source for the given server host name and port number: */
		Kinect::MultiplexedFrameSource* source=Kinect::MultiplexedFrameSource::create(Comm::openTCPPipe(hostName.c_str(),port));
		
		/* Use the server's first component stream as the camera device: */
		camera=source->getStream(0);
		}
	else
		{
		/* Open the 3D camera device of the selected index: */
		Kinect::DirectFrameSource* realCamera=Kinect::openDirectFrameSource(cameraIndex,false);
		Misc::ConfigurationFileSection cameraConfigurationSection=cfg.getSection(cameraConfiguration.c_str());
		realCamera->configure(cameraConfigurationSection);
		camera=realCamera;
		}
	frameSize=camera->getActualFrameSize(Kinect::FrameSource::DEPTH);
	
	/* Get the camera's per-pixel depth correction parameters and evaluate it on the depth frame's pixel grid: */
	Kinect::FrameSource::DepthCorrection* depthCorrection=camera->getDepthCorrectionParameters();
	if(depthCorrection!=0)
		{
		pixelDepthCorrection=depthCorrection->getPixelCorrection(frameSize);
		delete depthCorrection;
		}
	else
		{
		/* Create dummy per-pixel depth correction parameters: */
		pixelDepthCorrection=new PixelDepthCorrection[frameSize[1]*frameSize[0]];
		PixelDepthCorrection* pdcPtr=pixelDepthCorrection;
		for(unsigned int y=0;y<frameSize[1];++y)
			for(unsigned int x=0;x<frameSize[0];++x,++pdcPtr)
				{
				pdcPtr->scale=1.0f;
				pdcPtr->offset=0.0f;
				}
		}
	
	/* Get the camera's intrinsic parameters: */
	cameraIps=camera->getIntrinsicParameters();
	
	/* Read the sandbox layout file: */
	Geometry::Plane<double,3> basePlane;
	Geometry::Point<double,3> basePlaneCorners[4];
	{
	IO::ValueSource layoutSource(IO::openFile(sandboxLayoutFileName.c_str()));
	layoutSource.skipWs();
	
	/* Read the base plane equation: */
	std::string s=layoutSource.readLine();
	basePlane=Misc::ValueCoder<Geometry::Plane<double,3> >::decode(s.c_str(),s.c_str()+s.length());
	basePlane.normalize();
	
	/* Read the corners of the base quadrilateral and project them into the base plane: */
	for(int i=0;i<4;++i)
		{
		layoutSource.skipWs();
		s=layoutSource.readLine();
		basePlaneCorners[i]=basePlane.project(Misc::ValueCoder<Geometry::Point<double,3> >::decode(s.c_str(),s.c_str()+s.length()));
		}
	}
	
	/* Limit the valid elevation range to the intersection of the extents of all height color maps: */
	for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
		if(rsIt->elevationColorMap!=0)
			{
			Math::Interval<double> mapRange(rsIt->elevationColorMap->getScalarRangeMin(),rsIt->elevationColorMap->getScalarRangeMax());
			elevationRange.intersectInterval(mapRange);
			}
	
	/* Scale all sizes by the given scale factor: */
	double sf=scale/100.0; // Scale factor from cm to final units
	for(int i=0;i<3;++i)
		for(int j=0;j<4;++j)
			cameraIps.depthProjection.getMatrix()(i,j)*=sf;
	basePlane=Geometry::Plane<double,3>(basePlane.getNormal(),basePlane.getOffset()*sf);

	/* Precompute the normalized base plane (nx,ny,nz,-offset) in camera space for the fistbump ring's in-plane distance: */
	{
	Vector bn=basePlane.getNormal();
	double bl=Geometry::mag(bn);
	if(bl<1.0e-9)
		bl=1.0;
	shockwaveBasePlaneVec4[0]=GLfloat(bn[0]/bl);
	shockwaveBasePlaneVec4[1]=GLfloat(bn[1]/bl);
	shockwaveBasePlaneVec4[2]=GLfloat(bn[2]/bl);
	shockwaveBasePlaneVec4[3]=GLfloat(-basePlane.getOffset()/bl);
	}

	for(int i=0;i<4;++i)
		for(int j=0;j<3;++j)
			basePlaneCorners[i][j]*=sf;
	if(elevationRange!=Math::Interval<double>::full)
		elevationRange*=sf;
	if(rainElevationRange!=Math::Interval<double>::full)
		rainElevationRange*=sf;
	for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
		{
		if(rsIt->elevationColorMap!=0)
			rsIt->elevationColorMap->setScalarRange(rsIt->elevationColorMap->getScalarRangeMin()*sf,rsIt->elevationColorMap->getScalarRangeMax()*sf);
		rsIt->contourLineSpacing*=sf;
		rsIt->waterOpacity/=sf;
		for(int i=0;i<4;++i)
			rsIt->projectorTransform.getMatrix()(i,3)*=sf;
		}
	rainStrength*=sf;
	sandBrushRadius*=sf;
	sandBrushRate*=sf;
	snowLine*=sf;
	snowMelt*=sf;
	evaporationRate*=sf;
	demDistScale*=sf;
	toyCfg.elevMin*=GLfloat(sf);
	toyCfg.elevMax*=GLfloat(sf);
	toyCfg.waterMaxDepth*=GLfloat(sf);
	toyCfg.waterFlowScale*=GLfloat(sf);

	/* Geometric and speed fistbump/wave parameters live in world units and scale with the scale factor like rainStrength: */
	if(heartsMinFists<1)
		heartsMinFists=1;
	if(heartsFistConfidence<0.0)
		heartsFistConfidence=0.0;
	else if(heartsFistConfidence>1.0)
		heartsFistConfidence=1.0;
	if(heartsHoldSec<0.0)
		heartsHoldSec=0.0;
	if(heartsCooldownSec<0.0)
		heartsCooldownSec=0.0;
	if(heartsDurationSec<0.0)
		heartsDurationSec=0.0;
	if(heartsGroupRadius<0.0)
		heartsGroupRadius=0.0;
	if(heartsCenterRadius<0.0)
		heartsCenterRadius=0.0;
	if(heartsOpacity<0.0f)
		heartsOpacity=0.0f;
	else if(heartsOpacity>1.0f)
		heartsOpacity=1.0f;
	heartsGroupRadius*=sf;
	heartsCenterRadius*=sf;
	fistHandMatchDist*=sf;
	fistMinClosingSpeed*=sf;
	fistCooldownRadius*=sf;
	fistMaxStrengthSpeed*=sf;
	waveSpeed*=sf;
	waveMaxRadius*=sf;
	waveRingWidth*=GLfloat(sf);

	/* Create the frame filter object: */
	frameFilter=new FrameFilter(frameSize,numAveragingSlots,pixelDepthCorrection,cameraIps.depthProjection,basePlane);
	frameFilter->setValidElevationInterval(cameraIps.depthProjection,basePlane,elevationRange.getMin(),elevationRange.getMax());
	frameFilter->setStableParameters(minNumSamples,maxVariance);

	/* Calibrate the sand-sculpting brush: probe the depth projection at the box
	   center to convert world units to depth-image pixels and raw depth units,
	   and mirror FrameFilter's valid-elevation planes for result clamping: */
	{
	sculptDepthProjectionInv=Geometry::invert(cameraIps.depthProjection);
	sculptBasePlane=basePlane;
	Point boxCenter=basePlaneCorners[0];
	for(int i=1;i<4;++i)
		boxCenter+=(basePlaneCorners[i]-Point::origin);
	for(int i=0;i<3;++i)
		boxCenter[i]/=Scalar(4);
	boxCenter=basePlane.project(boxCenter);
	Vector nUnit=basePlane.getNormal();
	nUnit.normalize();
	Point dic0=sculptDepthProjectionInv.transform(boxCenter);
	Point dicN=sculptDepthProjectionInv.transform(boxCenter+nUnit);
	sculptRawPerWorld=Math::abs(dicN[2]-dic0[2]);
	Vector xUnit=Geometry::normal(nUnit);
	xUnit.normalize();
	Point dicX=sculptDepthProjectionInv.transform(boxCenter+xUnit);
	sculptPxPerWorld=Math::sqrt(Math::sqr(dicX[0]-dic0[0])+Math::sqr(dicX[1]-dic0[1]));
	sculptOffsetLimit=(elevationRange.getMax()-elevationRange.getMin())*sculptRawPerWorld;
	PTransform::HVector minPlaneCc(basePlane.getNormal());
	minPlaneCc[3]=-(basePlane.getOffset()+elevationRange.getMin()*basePlane.getNormal().mag());
	PTransform::HVector minPlaneDic(cameraIps.depthProjection.getMatrix().transposeMultiply(minPlaneCc));
	for(int i=0;i<4;++i)
		sculptMinPlane[i]=float(minPlaneDic[i]);
	PTransform::HVector maxPlaneCc(basePlane.getNormal());
	maxPlaneCc[3]=-(basePlane.getOffset()+elevationRange.getMax()*basePlane.getNormal().mag());
	PTransform::HVector maxPlaneDic(cameraIps.depthProjection.getMatrix().transposeMultiply(maxPlaneCc));
	for(int i=0;i<4;++i)
		sculptMaxPlane[i]=float(maxPlaneDic[i]);
	sculptOffsets.assign(size_t(frameSize[1])*size_t(frameSize[0]),0.0f);
	}
	frameFilter->setHysteresis(hysteresis);
	frameFilter->setSpatialFilter(true);
	frameFilter->setOutputFrameFunction(Misc::createFunctionCall(this,&Sandbox::receiveFilteredFrame));
	
	/* Create the depth image renderer: */
	depthImageRenderer=new DepthImageRenderer(frameSize);
	depthImageRenderer->setIntrinsics(cameraIps);
	depthImageRenderer->setBasePlane(basePlane);
	
	{
	/* Calculate the transformation from camera space to sandbox space: */
	ONTransform::Vector z=basePlane.getNormal();
	ONTransform::Vector x=(basePlaneCorners[1]-basePlaneCorners[0])+(basePlaneCorners[3]-basePlaneCorners[2]);
	ONTransform::Vector y=z^x;
	boxTransform=ONTransform::rotate(Geometry::invert(ONTransform::Rotation::fromBaseVectors(x,y)));
	ONTransform::Point center=Geometry::mid(Geometry::mid(basePlaneCorners[0],basePlaneCorners[1]),Geometry::mid(basePlaneCorners[2],basePlaneCorners[3]));
	boxTransform*=ONTransform::translateToOriginFrom(center);
	
	if(clipToBox)
		{
		/* Set up clipping planes to limit rendering to the sandbox area: */
		Vrui::getClipPlaneManager()->createClipPlane(false,Vrui::Plane(z^(basePlaneCorners[1]-basePlaneCorners[0]),basePlaneCorners[0]));
		Vrui::getClipPlaneManager()->createClipPlane(false,Vrui::Plane(z^(basePlaneCorners[3]-basePlaneCorners[1]),basePlaneCorners[1]));
		Vrui::getClipPlaneManager()->createClipPlane(false,Vrui::Plane(z^(basePlaneCorners[2]-basePlaneCorners[3]),basePlaneCorners[3]));
		Vrui::getClipPlaneManager()->createClipPlane(false,Vrui::Plane(z^(basePlaneCorners[0]-basePlaneCorners[2]),basePlaneCorners[2]));
		}
	
	/* Calculate the size of the sandbox area: */
	boxSize=Geometry::dist(center,basePlaneCorners[0]);
	for(int i=1;i<4;++i)
		boxSize=Math::max(boxSize,Geometry::dist(center,basePlaneCorners[i]));

	/* Calculate the top-right anchor of the world-name overlay in baseplane space (2cm margin, floating 0.5cm above the base plane; cm values scaled by the sandbox scale factor): */
	Scalar labelMax[2]={Scalar(0),Scalar(0)};
	for(int i=0;i<4;++i)
		{
		ONTransform::Point bp=boxTransform.transform(basePlaneCorners[i]);
		for(int j=0;j<2;++j)
			labelMax[j]=Math::max(labelMax[j],Math::abs(bp[j]));
		}
	worldLabelAnchor[0]=GLfloat(labelMax[0]-2.0*sf);
	worldLabelAnchor[1]=GLfloat(labelMax[1]-2.0*sf);
	worldLabelAnchor[2]=GLfloat(0.5*sf);
	}

	/* Create the world-name overlay font and label (text height chosen so capital letters project roughly 1 inch tall on the sand): */
	try
		{
		worldLabelFont=new GLFont("HelveticaBoldUpright");
		if(!worldLabelFont->isValid())
			throw std::runtime_error("font HelveticaBoldUpright not found");
		worldLabelFont->setTextHeight(GLfloat(3.5*sf));
		worldLabel=new GLLabel("",*worldLabelFont);
		}
	catch(const std::runtime_error& err)
		{
		std::cerr<<"Disabling world-name overlay due to exception "<<err.what()<<std::endl;
		delete worldLabel;
		worldLabel=0;
		delete worldLabelFont;
		worldLabelFont=0;
		}
	
	/* Calculate a bounding box around all potential surfaces: */
	bbox=Box::empty;
	for(int i=0;i<4;++i)
		{
		bbox.addPoint(basePlaneCorners[i]+basePlane.getNormal()*elevationRange.getMin());
		bbox.addPoint(basePlaneCorners[i]+basePlane.getNormal()*elevationRange.getMax());
		}
	
	if(waterSpeed>0.0)
		{
		/* Initialize the water flow simulator: */
		waterTable=new WaterTable2(wtSize,depthImageRenderer,basePlaneCorners);
		waterTable->setElevationRange(elevationRange.getMin(),rainElevationRange.getMax());
		if(engineering)
			waterTable->setMode(WaterTable2::Engineering);
		if(waterMinTimeStep>0.0f)
			waterTable->forceMinStepSize(waterMinTimeStep);
		waterTable->setAmortizeCfl(waterAmortizeCfl);
		/* Reflecting edge walls: skip the dry-boundary pass so water pools
		   against the box edges (like the physical walls) instead of draining
		   off the surface. */
		waterTable->setDryBoundary(!waterEdgeWalls);
		snowLine=Math::clamp(snowLine,elevationRange.getMin(),elevationRange.getMax());
		waterTable->setSnowLine(snowLine);
		waterTable->setSnowMelt(snowMelt);
		waterTable->setWaterDeposit(evaporationRate);
		
			/* Create the property grid creator object: */
			propertyGridCreator=new PropertyGridCreator(*waterTable,*camera);
			propertyGridCreator->setRoughness(GLfloat(waterRoughness));
			propertyGridCreator->setAbsorption(GLfloat(waterAbsorption));
			waterTable->setPropertyGridCreator(propertyGridCreator);

		/* Create the crust bloom ("sparkling crustaceans") overlay, matching the water grid size: */
		crustCmScale=sf; // Remember the cm->world scale factor for later control-pipe commands
		crustField=new CrustField(wtSize,waterTable);
		crustField->setElevationRange(GLfloat(elevationRange.getMin()),GLfloat(elevationRange.getMax()));
		GLfloat crustInitCenter=haveCrustBandCenter?GLfloat(crustBandCenter*sf):GLfloat((elevationRange.getMin()+elevationRange.getMax())*0.5);
		GLfloat crustInitHalfWidth=GLfloat(0.5*crustBandWidth*sf);
		crustField->setBand(crustInitCenter,crustInitHalfWidth);
		/* Cache the cfg-applied band so an egg (Volcano) payoff reverts to it, not a hardcoded default (Task 9): */
		lastCrustBandCenter=crustInitCenter;
		lastCrustBandWidth=crustInitHalfWidth;
		crustField->setBloomTime(float(crustBloomTime));
		crustField->setDisturbThreshold(GLfloat(crustDisturbThreshold*sf));
		crustField->setSlimeSuppress(GLfloat(crustSlimeSuppress));
		crustField->setEnabled(crustEnabled);

		/* Create the Gray-Scott reaction-diffusion overlay, matching the water grid size: */
		reactionField=new ReactionField(wtSize,waterTable);
		rdCmScale=sf; // Remember the cm->world scale factor for control-pipe commands
		reactionField->setElevationRange(GLfloat(rdElevMinCm*sf),GLfloat(rdElevMaxCm*sf));
		reactionField->setSquidWormElevations(GLfloat(1.0*sf),GLfloat(3.0*sf),GLfloat(-9.0*sf));
		reactionField->setEnabled(rdEnabled);
		reactionField->setNumStepsPerFrame(rdStepsPerFrame);

		/* Create the Physarum living-network overlay, matching the water grid size: */
		Physarum::Config physarumConfig;
		physarumConfig.width=int(wtSize[0]);
		physarumConfig.height=int(wtSize[1]);
		physarumConfig.numAgents=physarumAgents;
		physarumConfig.elevMin=physarumElevMinCm*sf;
		physarumConfig.elevMax=physarumElevMaxCm*sf;
		physarumConfig.wetDepthThreshold=physarumWetDepthCm*sf;
		physarumConfig.maxNodes=physarumMaxNodes;
		physarumConfig.decayPerSecond=physarumDecay;
		physarumConfig.diffusePerSecond=physarumDiffuse;
		physarumConfig.slopeCostWeight=physarumSlopeCost;
		physarumConfig.ageGrowPerSecond=physarumAgeGrowRate;
		physarumConfig.ageDecayPerSecond=physarumAgeDecayRate;
		physarumField=new PhysarumField(wtSize,waterTable,physarumConfig);
		physarumField->setEnabled(physarumEnabled);
		reactionField->setPhysarumField(physarumField);
		crustField->setPhysarumField(physarumField);
		physarumBathymetry=new GLfloat[std::size_t(wtSize[0]-1)*std::size_t(wtSize[1]-1)];
		physarumWaterLevel=new GLfloat[std::size_t(wtSize[0])*std::size_t(wtSize[1])];
		physarumWaterDepth=new GLfloat[std::size_t(wtSize[0])*std::size_t(wtSize[1])];
		crustBloomCPU=new GLfloat[std::size_t(wtSize[0])*std::size_t(wtSize[1])];
		physarumBathymetryReady=false;
		physarumNextReadbackTime=0.0;
		crustBloomReady=false;
		crustBloomNextReadTime=0.0;

		/* Persist the node-detection parameters as members (sf is only in scope
		   here, inside the constructor) for Task 9's frame()-side node scan to use: */
		physarumNodeDepthThreshold=physarumNodeDepthCm*sf;
		physarumNodeWaterAmplify=physarumNodeWaterAmplifyCfg;

		/* Create the easter-egg trigger watcher (own throttled readback buffers,
		   sized exactly like the Physarum overlay's grids above; the drain in
		   display() is a verbatim clone of the Physarum drain, so eggWaterDepth
		   is the wxh cell-centered grid the same conversion loop writes): */
		if(eggsEnabled)
			{
			eggBathymetry=new GLfloat[std::size_t(wtSize[0]-1)*std::size_t(wtSize[1]-1)];
			eggWaterLevel=new GLfloat[std::size_t(wtSize[0])*std::size_t(wtSize[1])];
			eggWaterDepth=new GLfloat[std::size_t(wtSize[0])*std::size_t(wtSize[1])];
			eggEngine=new Eggs::EggEngine(eggCfg);
			eggNextScanTime=0.0;
			eggGridsFresh=false;
			}

		/* Auto-seed so the field never sits blank in an unattended loop. These
		   seeds queue in the field's ring buffer (size 16) and get stamped on the
		   first rendered frame, so keep the startup burst within the ring so none
		   are dropped. Reaction only — this adds no water. */
		if(rdEnabled&&rdAutoSeed)
			{
			int startupSeeds=rdAutoSeedCount;
			if(startupSeeds>16)
				startupSeeds=16;
			for(int i=0;i<startupSeeds;++i)
				reactionField->seedRandom(4.0f);
			}

		/* Create the Shadertoy-style offscreen overlay adapter. */
		shadertoyAdapter=new ShadertoyAdapter(toyCfg,waterTable);

		/* Create the whale-vs-kraken abyss game (nav field + creature sim); it reads
		   terrain via the grid read-back path and needs the water simulation: */
		abyssSeaLevel=abyssSeaLevelCm*sf;
		abyssWhaleDraft=abyssWhaleDraftCm*sf;
		navField=new NavField;
		navField->setSeaLevel(float(abyssSeaLevel),float(abyssWhaleDraft));
		navField->setBorderCells(abyssBorderCells);
		abyssGame=new AbyssGame(20260702u);
		abyssGame->setCounts(abyssNumWhales,abyssNumKrakens);
		abyssGame->setEcologyParams(float(squidDepthThresholdCm*sf),cellsPerSquidCfg,maxSquidsCfg,float(squidAreaPerSquidCm2),
		    float(huntIntervalMinS),float(huntIntervalMaxS),
		    float(squidRespawnMinS),float(squidRespawnMaxS),float(huntEscapeChanceCfg));
		rdDisturbThreshold=rdDisturbThresholdCm*sf;
		rdWipeRadius=float(rdWipeRadiusCells);
		abyssBathymetry=new GLfloat[size_t(wtSize[0]-1)*size_t(wtSize[1]-1)];

		/* Create the abyss creature sprite atlas (bitmap flipbook). The atlas
		   path is resolved relative to the config directory, the same way the
		   elevation color map and box layout files are (see ElevationColorMap): */
		std::string abyssAtlasPath=CONFIG_CONFIGDIR;
		abyssAtlasPath.append("/abyss-sprites/atlas.png");
		abyssSpriteAtlas=new AbyssSpriteAtlas(abyssAtlasPath);
		for(int i=0;i<7;++i)
			{
			abyssSprPhase[i]=0.0f;
			abyssSprLastClip[i]=-1;
			abyssSprRollWait[i]=15.0f+float(i)*7.0f; // stagger first display rolls
			abyssSprRollLeft[i]=0.0f;
			}
		for(int i=0;i<24;++i)
			abyssFishSprPhase[i]=0.0f;
		abyssGullsInit=false;
		abyssTurtleInit=false;

		/* Create the hand extractor object: */
		handExtractor=new HandExtractor(frameSize,pixelDepthCorrection,cameraIps.depthProjection);

		/* Tune segmentation and blob/fist acceptance so sand is separated from hands and fists are recognized: */
		if(handMaxFgDepth!=0U)
			handExtractor->setMaxFgDepth((HandExtractor::DepthPixel)handMaxFgDepth);
		handExtractor->setBlobSizeRange(handMinBlobSize,handMaxBlobSize);
		handExtractor->setMaxDepthDist(handMaxDepthDist);
		handExtractor->setFistRoundness(handFistRoundness);
		handExtractor->setFistAreaRange(handFistMinArea,handFistMaxArea);

		/* Compute the decoupled, sf-scaled water-injection strength for shockwave rings (tracks world units like rainStrength): */
		waveWaterStrength=cfg.retrieveValue<GLfloat>("./waveWaterStrength",0.1f)*GLfloat(sf);

		/* Register a render function with the water table: */
		addWaterFunction=Misc::createFunctionCall(this,&Sandbox::addWater);
		waterTable->addRenderFunction(addWaterFunction);
		addWaterFunctionRegistered=true;

		/* Create the fistbump energy-wave detection pipeline: */
		FistBump::HandTracker::Config htCfg;
		htCfg.maxMatchDist=fistHandMatchDist;
		htCfg.fistMaxFingers=fistMaxFingers;
		handTracker=new FistBump::HandTracker(htCfg);
		FistBump::FistBumpDetector::Config fdCfg;
		fdCfg.minFistConfidence=fistMinConfidence;
		fdCfg.minClosingSpeed=fistMinClosingSpeed;
		fdCfg.contactDistFactor=fistContactDistFactor;
		fdCfg.cooldown=fistCooldown;
		fdCfg.cooldownRadius=fistCooldownRadius;
		fdCfg.maxStrengthSpeed=fistMaxStrengthSpeed;
		fistBumpDetector=new FistBump::FistBumpDetector(fdCfg);
		FistBump::ShockwaveManager::Config swCfg;
		swCfg.speed=waveSpeed;
		swCfg.maxRadius=waveMaxRadius;
		swCfg.ringWidth=waveRingWidth;
		swCfg.baseAmplitude=waveBaseAmplitude;
		swCfg.lifetime=waveLifetime;
		swCfg.color[0]=waveColor[0];
		swCfg.color[1]=waveColor[1];
		swCfg.color[2]=waveColor[2];
		swCfg.maxActive=std::size_t(waveMaxActive>0?(waveMaxActive>FistBump::kMaxShockwaves?FistBump::kMaxShockwaves:waveMaxActive):0);
		shockwaveManager=new FistBump::ShockwaveManager(swCfg);
		if(fistBumpEnabled)
			{
			addShockwaveWaterFunction=Misc::createFunctionCall(this,&Sandbox::addShockwaveWater);
			waterTable->addRenderFunction(addShockwaveWaterFunction);
			}

		/* Register the full-domain faucet/drain render function (no-op while globalWaterRate is zero): */
		addGlobalWaterFunction=Misc::createFunctionCall(this,&Sandbox::addGlobalWater);
		waterTable->addRenderFunction(addGlobalWaterFunction);
		}
	
	/* Start streaming color and depth frames: */
	if(propertyGridCreator!=0)
		camera->startStreaming(Misc::createFunctionCall(propertyGridCreator,&PropertyGridCreator::receiveRawFrame),Misc::createFunctionCall(this,&Sandbox::rawDepthFrameDispatcher));
	else
		camera->startStreaming(0,Misc::createFunctionCall(this,&Sandbox::rawDepthFrameDispatcher));
	
	if(useRemoteServer)
		{
		/* Create a remote server: */
		try
			{
			remoteServer=new RemoteServer(this,remoteServerPortId,1.0/30.0);
			}
		catch(const std::runtime_error& err)
			{
			Misc::formattedConsoleError("Sandbox: Unable to create remote server on port %d due to exception %s",remoteServerPortId,err.what());
			}
		}
	
	/* Initialize all surface renderers: */
	for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
		{
		/* Calculate the texture mapping plane for this renderer's height map: */
		if(rsIt->elevationColorMap!=0)
			{
			if(haveHeightMapPlane)
				rsIt->elevationColorMap->calcTexturePlane(heightMapPlane);
			else
				rsIt->elevationColorMap->calcTexturePlane(depthImageRenderer);
			}
		
		/* Initialize the surface renderer: */
		rsIt->surfaceRenderer=new SurfaceRenderer(depthImageRenderer);
		rsIt->surfaceRenderer->setDrawContourLines(rsIt->useContourLines);
		rsIt->surfaceRenderer->setContourLineDistance(rsIt->contourLineSpacing);
		rsIt->surfaceRenderer->setElevationColorMap(rsIt->elevationColorMap);
		rsIt->surfaceRenderer->setIlluminate(rsIt->hillshade);
		if(waterTable!=0)
			{
			if(rsIt->renderWaterSurface)
				{
				/* Create a water renderer: */
				rsIt->waterRenderer=new WaterRenderer(waterTable);
				}
			else
				{
				rsIt->surfaceRenderer->setWaterTable(waterTable);
				rsIt->surfaceRenderer->setCrustField(crustField);
				rsIt->surfaceRenderer->setReactionField(reactionField);
				rsIt->surfaceRenderer->setPhysarumField(physarumField);
				rsIt->surfaceRenderer->setShadertoyAdapter(shadertoyAdapter);
				rsIt->surfaceRenderer->setAbyssEnabled(abyssEnabled&&abyssGame!=0);
				rsIt->surfaceRenderer->setAbyssSpriteAtlas(abyssSpriteAtlas);
				rsIt->surfaceRenderer->setWaterOpacity(rsIt->waterOpacity);
				}
			}
		}
	
	#if 0
	/* Create a fixed-position light source: */
	sun=Vrui::getLightsourceManager()->createLightsource(true);
	for(int i=0;i<Vrui::getNumViewers();++i)
		Vrui::getViewer(i)->setHeadlightState(false);
	sun->enable();
	sun->getLight().position=GLLight::Position(1,0,1,0);
	#endif
	
	/* Create the GUI: */
	mainMenu=createMainMenu();
	Vrui::setMainMenu(mainMenu);
	if(waterTable!=0)
		waterControlDialog=createWaterControlDialog();
	
	/* Initialize the custom tool classes: */
	GlobalWaterTool::initClass(*Vrui::getToolManager());
	LocalWaterTool::initClass(*Vrui::getToolManager());
	SandSculptTool::initClass(*Vrui::getToolManager());
	addEventTool("Pause Topography",0,0);
	addEventTool("Set Roughness",0,1);
	addEventTool("Set Absorption",0,2);

	/* Festival keyboard actions (bind to number keys via the per-application
	   Vrui config, e.g. ~/.config/Vrui-14.1/Applications/SARndbox.cfg; the
	   generated tool class names are VruiApplicationEventToolClass3..11 in
	   this registration order — keep repo copy etc/vrui-app-SARndbox.cfg in sync): */
	addEventTool("Previous World",0,3);
	addEventTool("Next World",0,4);
	addEventTool("Color Cycle Slower",0,5);
	addEventTool("Color Cycle Faster",0,6);
	addEventTool("Wave Burst",0,7);
	addEventTool("Spawn Whale",0,8);
	addEventTool("Spawn Kraken",0,9);
	addEventTool("Abyss Reset",0,10);
	addEventTool("Seed Reaction",0,11);

	if(!controlPipeName.empty())
		{
		/* Open the control FIFO read/write in non-blocking mode so the app
		   keeps its own endpoint alive even when no external writer is attached. */
		controlPipeFd=open(controlPipeName.c_str(),O_RDWR|O_NONBLOCK);
		if(controlPipeFd<0)
			std::cerr<<"Unable to open control pipe "<<controlPipeName<<"; ignoring"<<std::endl;
		else
			{
			/* Ensure that the opened file is actually a FIFO: */
			struct stat controlPipeStat;
			if(fstat(controlPipeFd,&controlPipeStat)!=0||!S_ISFIFO(controlPipeStat.st_mode))
				{
				std::cerr<<"Control pipe "<<controlPipeName<<" is not a FIFO; ignoring"<<std::endl;
				close(controlPipeFd);
				controlPipeFd=-1;
				}
			}
		}
	
	/* Inhibit the screen saver: */
	Vrui::inhibitScreenSaver();
	
	/* Set the linear unit to support proper scaling: */
	Vrui::getCoordinateManager()->setUnit(Geometry::LinearUnit(Geometry::LinearUnit::METER,1.0));
	}

Sandbox::~Sandbox(void)
	{
	/* Stop streaming color and depth frames: */
	camera->stopStreaming();
	delete camera;
	delete frameFilter;
	
	/* Delete helper objects: */
	delete handExtractor;
	delete abyssGame;
	delete abyssSpriteAtlas;
	delete[] rdPrevBathymetry;
	delete navField;
	/* Deactivate any in-flight grid read-back so no display() callback can
	   touch the bathymetry buffer after it is freed: */
	gridRequest.getRequest();
	delete[] abyssBathymetry;
	delete crustField;
	delete reactionField;
	delete physarumField;
	delete shadertoyAdapter;
	/* Deactivate any in-flight grid read-back so no display() callback can
	   touch the buffers after they are freed: */
	physarumGridRequest.getRequest();
	delete[] physarumBathymetry;
	delete[] physarumWaterLevel;
	delete[] physarumWaterDepth;
	delete[] crustBloomCPU;
	/* Deactivate any in-flight egg grid read-back before freeing its buffers: */
	eggGridRequest.getRequest();
	delete eggEngine;
	delete[] eggBathymetry;
	delete[] eggWaterLevel;
	delete[] eggWaterDepth;
	delete propertyGridCreator;
	delete waterTable;
	delete depthImageRenderer;
	delete addWaterFunction;
	delete handTracker;
	delete fistBumpDetector;
	delete shockwaveManager;
	delete addShockwaveWaterFunction;
	delete addGlobalWaterFunction;
	delete[] pixelDepthCorrection;
	delete remoteServer;
	
	delete mainMenu;
	delete waterControlDialog;

	delete worldLabel;
	delete worldLabelFont;

	close(controlPipeFd);
	}

void Sandbox::toolDestructionCallback(Vrui::ToolManager::ToolDestructionCallbackData* cbData)
	{
	(void)cbData;
	}

namespace {

/****************
Helper functions:
****************/

std::vector<std::string> tokenizeLine(const char*& buffer)
	{
	std::vector<std::string> result;
	
	/* Skip initial whitespace but not end-of-line: */
	const char* bPtr=buffer;
	while(*bPtr!='\0'&&*bPtr!='\n'&&isspace(*bPtr))
		++bPtr;
	
	/* Extract white-space separated tokens until a newline or end-of-string are encountered: */
	while(*bPtr!='\0'&&*bPtr!='\n')
		{
		/* Remember the start of the current token: */
		const char* tokenStart=bPtr;
		
		/* Find the end of the current token: */
		while(*bPtr!='\0'&&!isspace(*bPtr))
			++bPtr;
		
		/* Extract the token: */
		result.push_back(std::string(tokenStart,bPtr));
		
		/* Skip whitespace but not end-of-line: */
		while(*bPtr!='\0'&&*bPtr!='\n'&&isspace(*bPtr))
			++bPtr;
		}
	
	/* Skip end-of-line: */
	if(*bPtr=='\n')
		++bPtr;
	
	/* Set the start of the next line and return the token list: */
	buffer=bPtr;
	return result;
	}

bool isToken(const std::string& token,const char* pattern)
	{
	return strcasecmp(token.c_str(),pattern)==0;
	}

ShadertoyAdapter::BlendMode parseToyBlendMode(const std::string& value)
	{
	if(strcasecmp(value.c_str(),"add")==0)
		return ShadertoyAdapter::BLEND_ADD;
	else if(strcasecmp(value.c_str(),"screen")==0)
		return ShadertoyAdapter::BLEND_SCREEN;
	else if(strcasecmp(value.c_str(),"mix")==0)
		return ShadertoyAdapter::BLEND_MIX;
	else if(strcasecmp(value.c_str(),"multiply")==0)
		return ShadertoyAdapter::BLEND_MULTIPLY;
	else if(strcasecmp(value.c_str(),"portal")==0)
		return ShadertoyAdapter::BLEND_PORTAL;
	else if(strcasecmp(value.c_str(),"softlight")==0)
		return ShadertoyAdapter::BLEND_SOFTLIGHT;
	else if(strcasecmp(value.c_str(),"warp")==0)
		return ShadertoyAdapter::BLEND_WARP;
	else
		{
		std::cerr<<"Unknown Shadertoy blend mode "<<value<<"; using screen"<<std::endl;
		return ShadertoyAdapter::BLEND_SCREEN;
		}
	}

ShadertoyAdapter::MouseMode parseToyMouseMode(const std::string& value)
	{
	if(strcasecmp(value.c_str(),"center")==0)
		return ShadertoyAdapter::MOUSE_FIXED_CENTER;
	else if(strcasecmp(value.c_str(),"cursor")==0)
		return ShadertoyAdapter::MOUSE_CURSOR;
	else if(strcasecmp(value.c_str(),"hand")==0)
		return ShadertoyAdapter::MOUSE_HAND_CENTROID;
	else if(strcasecmp(value.c_str(),"fist")==0)
		return ShadertoyAdapter::MOUSE_LAST_FISTBUMP;
	else
		{
		std::cerr<<"Unknown Shadertoy mouse mode "<<value<<"; using center"<<std::endl;
		return ShadertoyAdapter::MOUSE_FIXED_CENTER;
		}
	}

ShadertoyAdapter::ChannelSource parseToyChannelSource(const std::string& value)
	{
	if(strcasecmp(value.c_str(),"none")==0)
		return ShadertoyAdapter::CHANNEL_NONE;
	else if(strcasecmp(value.c_str(),"noise")==0)
		return ShadertoyAdapter::CHANNEL_NOISE;
	else if(strcasecmp(value.c_str(),"bathymetry")==0)
		return ShadertoyAdapter::CHANNEL_BATHYMETRY;
	else if(strcasecmp(value.c_str(),"water")==0)
		return ShadertoyAdapter::CHANNEL_WATER;
	else if(strcasecmp(value.c_str(),"reaction")==0)
		return ShadertoyAdapter::CHANNEL_REACTION;
	else if(strcasecmp(value.c_str(),"physarum")==0)
		return ShadertoyAdapter::CHANNEL_PHYSARUM;
	else if(strcasecmp(value.c_str(),"previous")==0)
		return ShadertoyAdapter::CHANNEL_PREVIOUS;
	else
		{
		std::cerr<<"Unknown Shadertoy channel source "<<value<<"; using none"<<std::endl;
		return ShadertoyAdapter::CHANNEL_NONE;
		}
	}

}

void Sandbox::applyBrush(double px,double py,double radiusPx,double deltaRaw)
	{
	/* Gaussian dab: sigma tied to the brush radius, support cut at 2.5 sigma: */
	double sigma=radiusPx/1.5;
	if(sigma<0.75)
		sigma=0.75;
	int support=int(sigma*2.5)+1;
	int x0=int(Math::floor(px))-support;
	int x1=int(Math::floor(px))+support;
	int y0=int(Math::floor(py))-support;
	int y1=int(Math::floor(py))+support;
	if(x0<0) x0=0;
	if(y0<0) y0=0;
	if(x1>int(frameSize[0])-1) x1=int(frameSize[0])-1;
	if(y1>int(frameSize[1])-1) y1=int(frameSize[1])-1;
	if(x0>x1||y0>y1)
		return;

	double twoSigma2=2.0*sigma*sigma;
	float limit=float(sculptOffsetLimit);
	for(int y=y0;y<=y1;++y)
		{
		float* row=&sculptOffsets[size_t(y)*frameSize[0]];
		for(int x=x0;x<=x1;++x)
			{
			double dx=double(x)+0.5-px;
			double dy=double(y)+0.5-py;
			float w=float(Math::exp(-(dx*dx+dy*dy)/twoSigma2));
			float o=row[x]+float(deltaRaw)*w;
			if(o>limit)
				o=limit;
			if(o<-limit)
				o=-limit;
			row[x]=o;
			}
		}
	sculptNonZero=true;
	++sculptVersion;
	}

void Sandbox::sculpt(const Geometry::Ray<Scalar,3>& ray,double dt,int sign)
	{
	/* Intersect the camera-space ray with the base plane: */
	const Vector& n=sculptBasePlane.getNormal();
	Scalar divisor=n*ray.getDirection();
	if(Math::abs(divisor)<Scalar(1.0e-12))
		return;
	Scalar lambda=(sculptBasePlane.getOffset()-n*ray.getOrigin())/divisor;
	if(lambda<Scalar(0))
		return;
	Point hit=ray(lambda);

	/* Map the hit point into depth-image pixel space and dab the brush.
	   Raising sand means moving the surface CLOSER to the camera, i.e.
	   DECREASING the raw depth value: */
	Point dic=sculptDepthProjectionInv.transform(hit);
	double deltaRaw=-double(sign)*sandBrushRate*dt*sculptRawPerWorld;
	applyBrush(dic[0],dic[1],sandBrushRadius*sculptPxPerWorld,deltaRaw);
	}

void Sandbox::rdWipeAtWorld(double wx,double wy)
	{
	/* Map a world-space (elevation-map xy) position into RD grid cells and wipe
	   the reaction pattern there; it reforms via auto-seed/growth. */
	if(reactionField==0||!reactionField->isEnabled()||waterTable==0)
		return;
	const WaterTable2::Box& dom=waterTable->getDomain();
	const Size& wts=waterTable->getSize();
	double dx=dom.max[0]-dom.min[0];
	double dy=dom.max[1]-dom.min[1];
	if(dx<1.0e-9||dy<1.0e-9)
		return;
	double fx=(wx-dom.min[0])/dx;
	double fy=(wy-dom.min[1])/dy;
	if(fx<0.0||fx>1.0||fy<0.0||fy>1.0)
		return;
	reactionField->wipe(GLfloat(fx*double(wts[0])),GLfloat(fy*double(wts[1])),rdWipeRadius);
	}

bool Sandbox::shadertoyWorldToToyPixels(double wx,double wy,GLfloat& tx,GLfloat& ty) const
	{
	/* Mirror rdWipeAtWorld's world -> domain fraction. Do not flip Y: water-grid
	   rows, the Shadertoy bridge's UV.y, and gl_FragCoord.y all increase in the
	   same direction, so iMouse rings land on the same row as bump/RD events. */
	if(shadertoyAdapter==0||waterTable==0)
		return false;
	const WaterTable2::Box& dom=waterTable->getDomain();
	double dx=dom.max[0]-dom.min[0];
	double dy=dom.max[1]-dom.min[1];
	if(dx<1.0e-9||dy<1.0e-9)
		return false;
	double fx=(wx-dom.min[0])/dx;
	double fy=(wy-dom.min[1])/dy;
	if(fx<0.0||fx>1.0||fy<0.0||fy>1.0)
		return false;
	const ShadertoyAdapter::Config& toyCfg=shadertoyAdapter->getConfig();
	tx=GLfloat(fx*double(toyCfg.width));
	ty=GLfloat(fy*double(toyCfg.height));
	return true;
	}

void Sandbox::noteShadertoyFistBump(const FistBump::BumpEvent& event) const
	{
	if(shadertoyAdapter==0||shadertoyAdapter->getConfig().mouseMode!=ShadertoyAdapter::MOUSE_LAST_FISTBUMP)
		return;
	GLfloat tx,ty;
	if(shadertoyWorldToToyPixels(event.position.x,event.position.y,tx,ty))
		shadertoyAdapter->noteClick(tx,ty);
	}

void Sandbox::updateShadertoyMouseFromInputs(void) const
	{
	if(shadertoyAdapter==0)
		return;
	if(heartsMouseValid&&heartsRestoreTime>0.0&&shadertoyAdapter->getConfig().shaderName=="Hearts")
		{
		shadertoyAdapter->setMouse(heartsMouseX,heartsMouseY,heartsMouseX,heartsMouseY);
		return;
		}

	switch(shadertoyAdapter->getConfig().mouseMode)
		{
		case ShadertoyAdapter::MOUSE_HAND_CENTROID:
			if(handTracker!=0)
				{
				const std::vector<FistBump::TrackedHand>& hts=handTracker->tracks();
				double sx=0.0;
				double sy=0.0;
				int count=0;
				for(std::vector<FistBump::TrackedHand>::const_iterator hIt=hts.begin();hIt!=hts.end();++hIt)
					{
					if(hIt->lost||hIt->matchedFrames<2)
						continue;
					sx+=hIt->center.x;
					sy+=hIt->center.y;
					++count;
					}
				if(count>0)
					{
					GLfloat tx,ty;
					if(shadertoyWorldToToyPixels(sx/double(count),sy/double(count),tx,ty))
						{
						shadertoyAdapter->setMouse(tx,ty,tx,ty);
						return;
						}
					}
				}
			shadertoyAdapter->holdPreviousMouse();
			break;

		case ShadertoyAdapter::MOUSE_LAST_FISTBUMP:
			/* Event-driven: accepted bumps call noteShadertoyFistBump(). */
			break;

		case ShadertoyAdapter::MOUSE_FIXED_CENTER:
		case ShadertoyAdapter::MOUSE_CURSOR:
			break;
		}
	}

void Sandbox::fireHeartsPayoff(double wx,double wy,double now)
	{
	if(shadertoyAdapter==0)
		return;
	GLfloat tx,ty;
	if(!shadertoyWorldToToyPixels(wx,wy,tx,ty))
		return;

	const ShadertoyAdapter::Config& toyCfg=shadertoyAdapter->getConfig();
	if(heartsRestoreTime<=0.0||toyCfg.shaderName!="Hearts")
		{
		heartsSavedShaderName=toyCfg.shaderName;
		heartsSavedEnabled=toyCfg.enabled;
		heartsSavedOpacity=toyCfg.opacity;
		}

	shadertoyAdapter->setShaderName("Hearts");
	shadertoyAdapter->setOpacity(heartsOpacity);
	shadertoyAdapter->setEnabled(true);
	shadertoyAdapter->setMouse(tx,ty,tx,ty);
	shadertoyAdapter->noteClick(tx,ty);
	heartsMouseValid=true;
	heartsMouseX=tx;
	heartsMouseY=ty;
	heartsRestoreTime=now+heartsDurationSec;
	}

void Sandbox::restoreHeartsPayoff(double now)
	{
	if(heartsRestoreTime<=0.0||now<heartsRestoreTime)
		return;

	if(shadertoyAdapter!=0&&shadertoyAdapter->getConfig().shaderName=="Hearts")
		{
		shadertoyAdapter->setShaderName(heartsSavedShaderName);
		shadertoyAdapter->setOpacity(heartsSavedOpacity);
		shadertoyAdapter->setEnabled(heartsSavedEnabled);
		}
	heartsRestoreTime=0.0;
	heartsSavedShaderName.clear();
	heartsMouseValid=false;
	}

void Sandbox::updateHeartsTrigger(double now)
	{
	if(!heartsEnabled||handTracker==0||shadertoyAdapter==0||waterTable==0)
		{
		heartsHoldStartTime=-1.0;
		return;
		}

	const std::vector<FistBump::TrackedHand>& hts=handTracker->tracks();
	double sx=0.0;
	double sy=0.0;
	int count=0;
	for(std::vector<FistBump::TrackedHand>::const_iterator hIt=hts.begin();hIt!=hts.end();++hIt)
		{
		if(hIt->lost||hIt->matchedFrames<3||hIt->fistConfidence<heartsFistConfidence)
			continue;
		sx+=hIt->center.x;
		sy+=hIt->center.y;
		++count;
		}

	bool condition=false;
	FistBump::Vec2 centroid;
	if(count>=heartsMinFists)
		{
		centroid=FistBump::Vec2(sx/double(count),sy/double(count));
		double groupRadius2=heartsGroupRadius*heartsGroupRadius;
		condition=true;
		for(std::vector<FistBump::TrackedHand>::const_iterator hIt=hts.begin();hIt!=hts.end();++hIt)
			{
			if(hIt->lost||hIt->matchedFrames<3||hIt->fistConfidence<heartsFistConfidence)
				continue;
			if(FistBump::dist2(hIt->center,centroid)>groupRadius2)
				{
				condition=false;
				break;
				}
			}
		if(condition)
			{
			const WaterTable2::Box& dom=waterTable->getDomain();
			FistBump::Vec2 domainCenter(0.5*(dom.min[0]+dom.max[0]),0.5*(dom.min[1]+dom.max[1]));
			double centerRadius2=heartsCenterRadius*heartsCenterRadius;
			if(FistBump::dist2(centroid,domainCenter)>centerRadius2)
				condition=false;
			}
		}

	if(condition)
		{
		if(heartsHoldStartTime<0.0)
			heartsHoldStartTime=now;
		if(now-heartsHoldStartTime>=heartsHoldSec&&now-heartsLastFireTime>=heartsCooldownSec)
			{
			fireHeartsPayoff(centroid.x,centroid.y,now);
			heartsLastFireTime=now;
			heartsHoldStartTime=now;
			}
		}
	else
		heartsHoldStartTime=-1.0;
	}

void Sandbox::resetWorldCycleClock(double now)
	{
	/* Restart the auto-cycle timer so the next automatic switch is a full interval away: */
	lastWorldCycleTime=now;
	worldCycleClockInitialized=true;
	}

void Sandbox::runWorldCommand(const std::string& command)
	{
	/* Launch the world-switch script in the background (same idiom as the key events)
	   and reset the auto-cycle clock so a manual switch is not immediately followed by
	   an automatic one: */
	if(command.empty())
		return;
	std::string cmd=command+" >/dev/null 2>&1 &";
	if(system(cmd.c_str())!=0)
		{ /* Script missing or failed to launch; not fatal */ }
	resetWorldCycleClock(Vrui::getApplicationTime());
	}

void Sandbox::runNextWorldCommand(void)
	{
	runWorldCommand(worldNextCommand);
	}

void Sandbox::runPreviousWorldCommand(void)
	{
	runWorldCommand(worldPrevCommand);
	}

void Sandbox::abyssReadBackCallback(GLfloat* bathymetryBuffer,GLfloat*,GLfloat*,void* userData)
	{
	/* Called from display() after the bathymetry grid has been written into
	   abyssBathymetry; flag it for consumption by the next frame() call: */
	Sandbox* thisPtr=static_cast<Sandbox*>(userData);
	thisPtr->abyssBathymetryReady=true;
	thisPtr->abyssBathymetryValid=true;
	}

void Sandbox::physarumReadBackCallback(GLfloat*,GLfloat*,GLfloat*,void* userData)
	{
	Sandbox* thisPtr=static_cast<Sandbox*>(userData);
	thisPtr->physarumBathymetryReady=true;
	}

void Sandbox::eggReadBackCallback(GLfloat*,GLfloat*,GLfloat*,void* userData)
	{
	/* Called from display() once the egg grids have been read back; flag a fresh
	   readback for the next frame() to evaluate (mirrors physarumReadBackCallback): */
	Sandbox* thisPtr=static_cast<Sandbox*>(userData);
	thisPtr->eggGridsFresh=true;
	}

namespace {

/* Convert egg-grid cell coords (gx,gy in a gw x gh grid) to the same world
   position the waveBurst control-pipe command builds: lerp the water-table
   domain by the cell-center fraction. The domain accessor is copied verbatim
   from the waveBurst branch; only the (0.5,0.5) domain-center fractions become
   (gx+0.5)/gw,(gy+0.5)/gh and the strength is parameterized, so every payoff
   shares one verified coordinate path. This is a purely visual shockwave seed:
   it constructs a BumpEvent and never adds water. */
FistBump::BumpEvent makeEggBump(WaterTable2* waterTable,float gx,float gy,int gw,int gh,float strength)
	{
	const WaterTable2::Box& dom=waterTable->getDomain();
	double fx=gw>0?double(gx+0.5f)/double(gw):0.5;
	double fy=gh>0?double(gy+0.5f)/double(gh):0.5;
	FistBump::BumpEvent e;
	e.position=FistBump::Vec2(dom.min[0]+fx*(dom.max[0]-dom.min[0]),dom.min[1]+fy*(dom.max[1]-dom.min[1]));
	e.strength=strength;
	e.time=Vrui::getApplicationTime();
	return e;
	}

}

void Sandbox::dispatchEggPayoff(const Eggs::EggEvent& event)
	{
	/* Real payoffs with cached-prior-state reverts. Every actuator is null-guarded
	   (shockwaveManager is null when the fistbump feature is off; crustField/
	   reactionField are null when the water sim is off), and no path adds water. */
	static const char* names[Eggs::NumEggs]={"Volcano","TwinPeaks","Lagoon","Flat","DeepDig"};
	Misc::formattedLogNote("Sandbox: easter egg %s fired at (%.1f, %.1f), value %.2f",names[event.id],event.x,event.y,event.value);

	double now=Vrui::getApplicationTime();
	/* eggEngine!=0 (the only path that reaches here) implies waterTable!=0: */
	const Size& wsize=waterTable->getSize();
	int gw=int(wsize[0])-1,gh=int(wsize[1])-1;

	/* Transient world-name-style overlay, mirroring the worldLabel control-pipe
	   branch (anchor top-right, restart the color cycle, show for 7 s): */
	auto showLabel=[this](const char* text)
		{
		if(worldLabel!=0)
			{
			worldLabel->setString(text);
			const GLLabel::Box::Vector& labelSize=worldLabel->getLabelSize();
			worldLabel->setOrigin(GLLabel::Box::Vector(worldLabelAnchor[0]-labelSize[0],worldLabelAnchor[1]-labelSize[1],worldLabelAnchor[2]));
			worldLabelEndTime=Vrui::getApplicationTime()+7.0;
			worldLabelPaletteIndex=-1;
			}
		};

	switch(event.id)
		{
		case Eggs::EggVolcano:
			{
			/* Elev-grid egg (event.x/y are vertex-grid cells): eruption ring + an
			   ember crust band at the crater rim elevation, reverting after 30 s. */
			if(shockwaveManager!=0)
				shockwaveManager->spawn(makeEggBump(waterTable,event.x,event.y,gw,gh,1.0f),now,true); // waterless: visual ring only
			if(crustField!=0)
				{
				crustField->setBand(GLfloat(event.value2),2.0f); // Ember band at the crater rim elevation (world units)
				crustField->setBloomTime(4.0f);
				eggVolcanoRevertTime=now+30.0;
				}
			showLabel("The mountain awakens");
			break;
			}
		case Eggs::EggTwinPeaks:
			{
			/* Elev-grid egg: two RD seeds now, then six shockwaves alternating
			   between the summits (scheduled in frame()'s pulse tick): */
			eggPulseAx=event.x; eggPulseAy=event.y;
			eggPulseBx=event.x2; eggPulseBy=event.y2;
			eggPulseCount=6;
			eggPulseNextTime=now;
			if(reactionField!=0)
				{
				reactionField->seed(event.x,event.y,4.0f);
				reactionField->seed(event.x2,event.y2,4.0f);
				}
			showLabel("The twin summits answer");
			break;
			}
		case Eggs::EggLagoon:
			{
			/* Depth-grid egg: ring the enclosed shoreline with RD seeds (shore
			   coords are depth-grid cells, the units reactionField->seed expects)
			   and warm the crust bloom. No shockwave, no water. */
			if(reactionField!=0)
				for(size_t i=0;i<event.shore.size();++i)
					reactionField->seed(GLfloat(event.shore[i].first),GLfloat(event.shore[i].second),2.0f);
			if(crustField!=0)
				crustField->setBloomTime(3.0f);
			showLabel("Atoll discovered");
			break;
			}
		case Eggs::EggFlat:
			{
			/* Elev-grid egg: snapshot the live cycling state, start a very slow
			   color cycle plus one gentle center ring, revert both after 60 s. */
			lastColorCycleOnBeforeEgg=lastColorCycleOn;
			lastColorCycleSpeedBeforeEgg=lastColorCycleSpeed;
			for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
				if(rsIt->elevationColorMap!=0)
					rsIt->elevationColorMap->setColorCycling(true,0.05f);
			eggFlatRevertTime=now+60.0;
			if(shockwaveManager!=0)
				shockwaveManager->spawn(makeEggBump(waterTable,event.x,event.y,gw,gh,0.3f),now,true); // waterless: visual ring only
			showLabel("Stillness");
			break;
			}
		case Eggs::EggDeepDig:
			{
			/* Elev-grid egg: a shockwave, then a brief kraken cameo despawned
			   after 20 s. When the abyss game is off, fall back to a violet RD
			   ring at the dig so there is still a visible payoff. */
			if(shockwaveManager!=0)
				shockwaveManager->spawn(makeEggBump(waterTable,event.x,event.y,gw,gh,0.8f),now,true); // waterless: visual ring only
			if(abyssGame!=0)
				{
				eggPrevWhaleCount=abyssGame->getNumWhales(); // Cache the LIVE whale count (incl. manual spawnWhale) so the despawn restores it exactly
				abyssGame->spawnKraken();
				eggKrakenDespawnTime=now+20.0;
				}
			else if(reactionField!=0)
				reactionField->seed(event.x,event.y,4.0f); // Violet-ring fallback when the abyss game is disabled
			showLabel("...something stirs below...");
			break;
			}
		default:
			break;
		}
	}

void Sandbox::frame(void)
	{
	/* Call the remote server's frame method: */
	if(remoteServer!=0)
		remoteServer->frame(Vrui::getApplicationTime());
	double frameNow=Vrui::getApplicationTime();
	restoreHeartsPayoff(frameNow);

	/* Auto-cycle to the next world on a timer; runNextWorldCommand() resets the clock on
	   dispatch (as do manual next/previous switches), so it never re-fires while a world
	   command could still be in flight: */
	double worldCycleNow=frameNow;
	if(!worldCycleClockInitialized)
		resetWorldCycleClock(worldCycleNow);
	else if(worldAutoCycle&&worldCycleIntervalSec>0.0&&worldCycleNow-lastWorldCycleTime>=worldCycleIntervalSec)
		runNextWorldCommand();

	/* Check if the filtered frame has been updated: */
	bool newDepthFrame=filteredFrames.lockNewValue();
	if(newDepthFrame)
		{
		sculptBaseFrame=filteredFrames.getLockedValue();
		sculptHaveFrame=true;
		}
	if(sculptNonZero&&sculptHaveFrame)
		{
		/* Hand the renderer the base frame plus the sculpt offsets whenever
		   either has changed: */
		if(newDepthFrame||sculptVersion!=sculptAppliedVersion)
			{
			size_t numPixels=size_t(frameSize[1])*size_t(frameSize[0]);
			if(!sculptScratchValid)
				{
				sculptScratch=Kinect::FrameBuffer(frameSize,numPixels*sizeof(float));
				sculptScratchValid=true;
				}
			const float* src=sculptBaseFrame.getData<float>();
			float* dst=sculptScratch.getData<float>();
			const float* off=&sculptOffsets[0];
			for(unsigned int y=0;y<frameSize[1];++y)
				for(unsigned int x=0;x<frameSize[0];++x,++src,++dst,++off)
					{
					float v=*src;
					if(*off!=0.0f)
						{
						v+=*off;
						/* Clamp the result into the valid raw-depth interval
						   at this pixel (mirrors FrameFilter's elevation
						   planes) so sculpting can't create invalid holes: */
						float fx=float(x)+0.5f,fy=float(y)+0.5f;
						if(sculptMinPlane[2]!=0.0f&&sculptMaxPlane[2]!=0.0f)
							{
							float rA=-(sculptMinPlane[0]*fx+sculptMinPlane[1]*fy+sculptMinPlane[3])/sculptMinPlane[2];
							float rB=-(sculptMaxPlane[0]*fx+sculptMaxPlane[1]*fy+sculptMaxPlane[3])/sculptMaxPlane[2];
							float rLo=rA<rB?rA:rB;
							float rHi=rA<rB?rB:rA;
							if(v<rLo+1.0f)
								v=rLo+1.0f;
							if(v>rHi-1.0f)
								v=rHi-1.0f;
							}
						}
					*dst=v;
					}
			sculptScratch.timeStamp=sculptBaseFrame.timeStamp;
			depthImageRenderer->setDepthImage(sculptScratch);
			sculptAppliedVersion=sculptVersion;
			}
		}
	else if(newDepthFrame)
		{
		/* Update the depth image renderer's depth image: */
		depthImageRenderer->setDepthImage(filteredFrames.getLockedValue());
		}
	
	if(handExtractor!=0)
		{
		/* Lock the most recent extracted hand list (advances the triple buffer every frame); remember if this frame brought new hands: */
		bool fistBumpNewHands=handExtractor->lockNewExtractedHands();
		double now=Vrui::getApplicationTime();

		if((fistBumpEnabled||heartsEnabled)&&handTracker!=0&&waterTable!=0)
			{
			/* Only run the velocity-sensitive tracker+detector when the hand data is actually new, so speeds aren't measured on the render clock over stale frames: */
			if(fistBumpNewHands)
				{
				/* Time-stamp tracker/detector updates with the depth frame's capture time so speeds aren't distorted by the render clock: */
				double captureTime=handExtractor->getLockedTimeStamp();
				const HandExtractor::HandList& hl=handExtractor->getLockedExtractedHands();
				const WaterTable2::ONTransform& bt=waterTable->getBaseTransform();
				std::vector<FistBump::HandSample> samples;
				samples.reserve(hl.size());
				for(HandExtractor::HandList::const_iterator hIt=hl.begin();hIt!=hl.end();++hIt)
					{
					Point ep=bt.transform(hIt->center);
					FistBump::HandSample s;
					s.center=FistBump::Vec2(ep[0],ep[1]);
					s.radius=hIt->radius;
					s.fingerCount=hIt->fingerCount;
					samples.push_back(s);
					}
				handTracker->update(samples,captureTime);
				if(fistBumpEnabled&&fistBumpDetector!=0&&shockwaveManager!=0)
					{
					std::vector<FistBump::BumpEvent> bumps=fistBumpDetector->update(handTracker->tracks(),captureTime);
					for(std::vector<FistBump::BumpEvent>::const_iterator bIt=bumps.begin();bIt!=bumps.end();++bIt)
						{
						shockwaveManager->spawn(*bIt,now);
						noteShadertoyFistBump(*bIt);
						rdWipeAtWorld(bIt->position.x,bIt->position.y); // fistbump also wipes RD
						}
					}
				}

			/* Advance shockwave animation every frame regardless of hand-data freshness: */
			if(fistBumpEnabled&&shockwaveManager!=0)
				shockwaveManager->update(now);
			}
		updateHeartsTrigger(now);

		#if 0
		
		/* Register/unregister the rain rendering function based on whether hands have been detected: */
		bool registerWaterFunction=!handExtractor->getLockedExtractedHands().empty();
		if(addWaterFunctionRegistered!=registerWaterFunction)
			{
			if(registerWaterFunction)
				waterTable->addRenderFunction(addWaterFunction);
			else
				waterTable->removeRenderFunction(addWaterFunction);
			addWaterFunctionRegistered=registerWaterFunction;
			}
		
		#endif
		}
	
	/* Gather active shockwaves to push to the surface renderers: */
	GLfloat swWaves[FistBump::kMaxShockwaves][4];
	GLfloat swColors[FistBump::kMaxShockwaves][4];
	int swCount=0;
	if(fistBumpEnabled&&shockwaveManager!=0&&waterTable!=0)
		{
		double now=Vrui::getApplicationTime();
		const WaterTable2::ONTransform& bt=waterTable->getBaseTransform();
		const std::vector<FistBump::Shockwave>& act=shockwaveManager->active();
		for(std::vector<FistBump::Shockwave>::const_iterator wIt=act.begin();wIt!=act.end()&&swCount<FistBump::kMaxShockwaves;++wIt)
			{
			Point o3=bt.inverseTransform(Point(wIt->origin.x,wIt->origin.y,0.0));
			swWaves[swCount][0]=GLfloat(o3[0]);
			swWaves[swCount][1]=GLfloat(o3[1]);
			swWaves[swCount][2]=GLfloat(o3[2]);
			swWaves[swCount][3]=GLfloat(wIt->radiusAt(now));
			swColors[swCount][0]=wIt->color[0];
			swColors[swCount][1]=wIt->color[1];
			swColors[swCount][2]=wIt->color[2];
			swColors[swCount][3]=GLfloat(wIt->amplitudeAt(now));
			++swCount;
			}

		/* Fill remaining slots with per-hand halo rings so users see that the
		   sandbox is tracking them. Halos live only in the shader uniform pool;
		   they never touch the water table (addShockwaveWater iterates the
		   shockwave manager, not these arrays). Bump waves take precedence for
		   the limited slots: */
		if(handHalosEnabled&&handTracker!=0)
			{
			/* Small fixed palette; each track keeps its color via its id: */
			static const GLfloat haloColors[6][3]=
				{
				{0.2f,0.9f,1.0f},{1.0f,0.6f,0.1f},{0.5f,1.0f,0.3f},
				{1.0f,0.3f,0.8f},{1.0f,1.0f,0.3f},{0.6f,0.4f,1.0f}
				};
			const std::vector<FistBump::TrackedHand>& hts=handTracker->tracks();
			for(std::vector<FistBump::TrackedHand>::const_iterator hIt=hts.begin();hIt!=hts.end()&&swCount<FistBump::kMaxShockwaves;++hIt)
				{
				if(hIt->lost||hIt->matchedFrames<2)
					continue;
				Point h3=bt.inverseTransform(Point(hIt->center.x,hIt->center.y,0.0));
				swWaves[swCount][0]=GLfloat(h3[0]);
				swWaves[swCount][1]=GLfloat(h3[1]);
				swWaves[swCount][2]=GLfloat(h3[2]);
				swWaves[swCount][3]=GLfloat(hIt->radius*1.2); // Ring just outside the hand
				const GLfloat* hc=haloColors[((hIt->id%6)+6)%6];
				swColors[swCount][0]=hc[0];
				swColors[swCount][1]=hc[1];
				swColors[swCount][2]=hc[2];
				swColors[swCount][3]=0.35f; // Gentle glow; slight warp is intentional (TUNE)
				++swCount;
				}
			}
		}

	/* Update the whale-vs-kraken abyss game and gather creature uniforms: */
		GLfloat crPos[8][4];
		GLfloat crParam[8][4];
		GLfloat crExtra[8][4];
		GLfloat fishPos[24][4];
		GLfloat fishParam[24][4];
		int turtleSlot=-1; // synthetic ambient slot carrying the beach turtle
		GLfloat fishRect[24][4]; // Per-ambient-fish sprite atlas UV rect (u0,v0,u1,v1)
		int crCount=0;
		int fishCount=0;
		/* Per-creature sprite (bitmap flipbook) state, parallel to crPos/crParam/crExtra: */
		GLfloat sprRectA[8][4];
		GLfloat sprRectB[8][4];
		GLfloat sprBlend[8];
		GLfloat sprDissolve[8];
		/* Circling-gull shadow uniforms (purely visual; always 3 when abyss is on): */
		GLfloat gullPos[3][4];
		GLfloat gullRect[3][4];
		int gullCount=0;
		for(int gi=0;gi<3;++gi)
			for(int gj=0;gj<4;++gj)
				{
				gullPos[gi][gj]=0.0f;
				gullRect[gi][gj]=0.0f;
				}
	if(abyssEnabled&&abyssGame!=0&&navField!=0&&waterTable!=0)
		{
		double now=Vrui::getApplicationTime();

		/* Feed freshly read-back terrain to the nav field and the spawn heuristics: */
		if(abyssBathymetryReady)
			{
			const Size& wts=waterTable->getSize();
			navField->updateTerrain(abyssBathymetry,int(wts[0])-1,int(wts[1])-1);
			const WaterTable2::Box& dom=waterTable->getDomain();
			double cmScale=rdCmScale>1.0e-9?rdCmScale:1.0;
			double widthCm=(dom.max[0]-dom.min[0])/cmScale;
			double heightCm=(dom.max[1]-dom.min[1])/cmScale;
			double cells=double((wts[0]-1)*(wts[1]-1));
			float terrainCellAreaCm2=cells>0.0?float(widthCm*heightCm/cells):0.0f;
			abyssGame->setTerrainHint(abyssBathymetry,int(wts[0])-1,int(wts[1])-1,terrainCellAreaCm2);

			/* RD terrain-change response: reseed the reaction wherever the
			   terrain height changed since the last read-back, so a fresh
			   pattern grows into the new shape (the F/k height coupling then
			   settles the regime). Coarse block scan; capped seeds so the RD
			   seed ring (16) never overflows. (Reuses the abyss read-back, so it
			   currently tracks terrain only while the abyss game is on.) */
			if(rdTerrainAdapt&&reactionField!=0&&reactionField->isEnabled())
				{
				int bw=int(wts[0])-1,bh=int(wts[1])-1;
				int n=bw*bh;
				if(rdPrevBathymetry!=0&&rdPrevBathySize==n)
					{
					const int BLK=16;     // block size in bathymetry cells
					const int MAXSEEDS=8; // per read-back cap (ring buffer is 16)
					int seeded=0;
					for(int by=0;by<bh&&seeded<MAXSEEDS;by+=BLK)
						for(int bx=0;bx<bw&&seeded<MAXSEEDS;bx+=BLK)
							{
							float peak=0.0f; int px=bx,py=by;
							int ey=(by+BLK<bh)?by+BLK:bh;
							int ex=(bx+BLK<bw)?bx+BLK:bw;
							for(int y=by;y<ey;++y)
								for(int x=bx;x<ex;++x)
									{
									int idx=y*bw+x;
									float d=abyssBathymetry[idx]-rdPrevBathymetry[idx];
									if(d<0.0f) d=-d;
									if(d>peak){ peak=d; px=x; py=y; }
									}
							if(peak>float(rdDisturbThreshold))
								{
								reactionField->seed(float(px),float(py),float(BLK)*0.4f);
								++seeded;
								}
							}
					}
				if(rdPrevBathySize!=n)
					{
					delete[] rdPrevBathymetry;
					rdPrevBathymetry=new GLfloat[n];
					rdPrevBathySize=n;
					}
				for(int i=0;i<n;++i) rdPrevBathymetry[i]=abyssBathymetry[i];
				}

			abyssBathymetryReady=false;
			abyssBathymetryPending=false;
			}

		/* Request a fresh terrain grid a few times per second (the read-back
		   happens in display() via the shared GridRequest slot): */
		if(!abyssBathymetryPending&&now>=abyssNextTerrainTime)
			{
			if(gridRequest.requestGrids(abyssBathymetry,0,0,&Sandbox::abyssReadBackCallback,this))
				{
				abyssBathymetryPending=true;
				abyssNextTerrainTime=now+0.25;
				}
			}

			/* Feed the previous frame's RD worm tip back into the squid sim so
			   the targeted squid can show slight avoidance while the worm closes. */
			if(rdSquidTargetIndex>=0&&rdSquidTargetIndex<abyssGame->getNumCreatures()&&rdSquidAnchorValid)
				{
				const AbyssGame::Creature& c=abyssGame->getCreature(rdSquidTargetIndex);
				if(c.species==1&&c.state!=AbyssGame::KRAKEN_RESPAWN&&c.state!=AbyssGame::KRAKEN_FIGHT)
					{
					const Size& wtsPressure=waterTable->getSize();
					float navToWaterXPressure=float(wtsPressure[0])/float(navField->getWidth());
					float navToWaterYPressure=float(wtsPressure[1])/float(navField->getHeight());
					float waterToNavX=1.0f/navToWaterXPressure;
					float waterToNavY=1.0f/navToWaterYPressure;
					GLfloat squidWaterX=c.x*navToWaterXPressure;
					GLfloat squidWaterY=c.y*navToWaterYPressure;
					GLfloat dx=squidWaterX-rdSquidFocusX;
					GLfloat dy=squidWaterY-rdSquidFocusY;
					GLfloat dist=Math::sqrt(dx*dx+dy*dy);
					GLfloat wormWidth=abyssCreatureSize*0.45f;
					if(wormWidth<5.0f)
						wormWidth=5.0f;
					GLfloat s=(dist-wormWidth*1.5f)/(wormWidth*6.0f);
					if(s<0.0f)
						s=0.0f;
					else if(s>1.0f)
						s=1.0f;
					s=s*s*(3.0f-2.0f*s);
					GLfloat pressure=rdSquidGrowthStrength*(1.0f-s);
					GLfloat radiusNav=wormWidth*7.5f*(waterToNavX+waterToNavY)*0.5f;
					if(radiusNav<2.0f)
						radiusNav=2.0f;
					abyssGame->setKrakenWormPressure(rdSquidTargetIndex,rdSquidFocusX*waterToNavX,rdSquidFocusY*waterToNavY,radiusNav,pressure);
					}
				}

			/* Advance the creature simulation: */
			abyssGame->update(Vrui::getFrameTime(),*navField);

			/* Reaction-diffusion worm capture: while a squid stays close enough
			   to reaction-friendly land, drive a narrow RD runner from the nearest
			   +1cm source toward it. The shader can temporarily override the deep
			   kill ramp only inside that source-to-tip corridor. */
			int squidTarget=-1;
			const Size& wtsForRd=waterTable->getSize();
			float navToWaterXForRd=float(wtsForRd[0])/float(navField->getWidth());
			float navToWaterYForRd=float(wtsForRd[1])/float(navField->getHeight());
			GLfloat squidWaterX=0.0f,squidWaterY=0.0f;
			int numForRd=abyssGame->getNumCreatures();
			for(int i=0;i<numForRd;++i)
				{
				const AbyssGame::Creature& c=abyssGame->getCreature(i);
				if(c.species!=1||c.state==AbyssGame::KRAKEN_RESPAWN||c.state==AbyssGame::KRAKEN_FIGHT)
					continue;
				if(i==rdSquidTargetIndex)
					{
					squidTarget=i;
					squidWaterX=c.x*navToWaterXForRd;
					squidWaterY=c.y*navToWaterYForRd;
					break;
					}
				if(squidTarget<0)
					{
					squidTarget=i;
					squidWaterX=c.x*navToWaterXForRd;
					squidWaterY=c.y*navToWaterYForRd;
					}
				}
				if(rdSquidWorm&&reactionField!=0&&reactionField->isEnabled()&&squidTarget>=0&&abyssBathymetryValid&&abyssBathymetry!=0)
					{
					double dt=Vrui::getFrameTime();
					GLfloat interactionWidth=abyssCreatureSize*0.45f;
					if(interactionWidth<5.0f)
						interactionWidth=5.0f;
					GLfloat tendrilWidth=abyssCreatureSize*0.22f;
					if(tendrilWidth<2.4f)
						tendrilWidth=2.4f;
					GLfloat wormReach=abyssCreatureSize*8.0f;
					if(wormReach<48.0f)
						wormReach=48.0f;
					GLfloat wormReach2=wormReach*wormReach;
					GLfloat landElevation=GLfloat(1.0*rdCmScale);
					int bathyW=int(wtsForRd[0])-1;
					int bathyH=int(wtsForRd[1])-1;

					bool targetChanged=squidTarget!=rdSquidTargetIndex;
					bool haveAnchor=false;
					bool currentAnchorUsable=false;
					GLfloat anchorX=0.0f,anchorY=0.0f,currentAnchorDist2=0.0f;
					if(!targetChanged&&rdSquidAnchorValid&&bathyW>0&&bathyH>0)
						{
						int ax=int(rdSquidAnchorX+0.5f);
						int ay=int(rdSquidAnchorY+0.5f);
						if(ax>=0&&ax<bathyW&&ay>=0&&ay<bathyH&&abyssBathymetry[ay*bathyW+ax]>=landElevation)
							{
							GLfloat dx=squidWaterX-rdSquidAnchorX;
							GLfloat dy=squidWaterY-rdSquidAnchorY;
							currentAnchorDist2=dx*dx+dy*dy;
							if(currentAnchorDist2<=wormReach2*1.75f)
								{
								currentAnchorUsable=true;
								anchorX=rdSquidAnchorX;
								anchorY=rdSquidAnchorY;
								haveAnchor=true;
								}
							}
						}

					bool foundLand=false;
					GLfloat bestX=0.0f,bestY=0.0f,bestD2=wormReach2;
					if(bathyW>0&&bathyH>0)
						{
						int sx=int(squidWaterX+0.5f);
						int sy=int(squidWaterY+0.5f);
						int search=int(wormReach+1.0f);
						int y0=sy-search;
						if(y0<0) y0=0;
						int y1=sy+search;
						if(y1>=bathyH) y1=bathyH-1;
						int x0=sx-search;
						if(x0<0) x0=0;
						int x1=sx+search;
						if(x1>=bathyW) x1=bathyW-1;
						for(int y=y0;y<=y1;++y)
							for(int x=x0;x<=x1;++x)
								{
								if(abyssBathymetry[y*bathyW+x]<landElevation)
									continue;
								GLfloat dx=squidWaterX-GLfloat(x);
								GLfloat dy=squidWaterY-GLfloat(y);
								GLfloat d2=dx*dx+dy*dy;
								if(d2<bestD2)
									{
									bestD2=d2;
									bestX=GLfloat(x);
									bestY=GLfloat(y);
									foundLand=true;
									}
								}
						}

					bool anchorChanged=false;
					if(foundLand&&(!currentAnchorUsable||targetChanged||bestD2<currentAnchorDist2*0.55f))
						{
						anchorX=bestX;
						anchorY=bestY;
						haveAnchor=true;
						GLfloat adx=anchorX-rdSquidAnchorX;
						GLfloat ady=anchorY-rdSquidAnchorY;
						anchorChanged=targetChanged||!rdSquidAnchorValid||(adx*adx+ady*ady>interactionWidth*interactionWidth*4.0f);
						}

					if(haveAnchor)
						{
						if(targetChanged||anchorChanged)
							{
							rdSquidTargetIndex=squidTarget;
							rdSquidTargetTime=0.0;
							rdSquidFocusX=anchorX;
							rdSquidFocusY=anchorY;
							rdSquidGrowthStrength=0.0f;
							}
						rdSquidAnchorX=anchorX;
						rdSquidAnchorY=anchorY;
						rdSquidAnchorValid=true;

						GLfloat dx=squidWaterX-rdSquidAnchorX;
						GLfloat dy=squidWaterY-rdSquidAnchorY;
						GLfloat anchorDist=Math::sqrt(dx*dx+dy*dy);
						GLfloat nearReach=wormReach*0.82f;
						GLfloat targetStrength;
						if(anchorDist<=nearReach)
							targetStrength=1.0f;
						else if(anchorDist>=wormReach)
							targetStrength=0.0f;
						else
							{
							GLfloat s=(anchorDist-nearReach)/(wormReach-nearReach);
							s=s*s*(3.0f-2.0f*s);
							targetStrength=1.0f-s;
							}

						GLfloat rate=targetStrength>=rdSquidGrowthStrength?GLfloat(4.0*dt):GLfloat(10.0*dt);
						if(rate>1.0f)
							rate=1.0f;
						rdSquidGrowthStrength+=GLfloat(targetStrength-rdSquidGrowthStrength)*rate;

						GLfloat tipTargetX=targetStrength>0.05f?squidWaterX:rdSquidAnchorX;
						GLfloat tipTargetY=targetStrength>0.05f?squidWaterY:rdSquidAnchorY;
						GLfloat tdx=tipTargetX-rdSquidFocusX;
						GLfloat tdy=tipTargetY-rdSquidFocusY;
						GLfloat tipDist=Math::sqrt(tdx*tdx+tdy*tdy);
						GLfloat wormTipSpeed=GLfloat(0.90f*0.5f*0.5f*(navToWaterXForRd+navToWaterYForRd));
						if(wormTipSpeed<2.0f)
							wormTipSpeed=2.0f;
						GLfloat closeness=0.0f;
						if(anchorDist>1.0e-4f)
							{
							closeness=1.0f-tipDist/anchorDist;
							if(closeness<0.0f)
								closeness=0.0f;
							else if(closeness>1.0f)
								closeness=1.0f;
							}
						wormTipSpeed*=1.0f+1.35f*closeness;
						GLfloat move=wormTipSpeed*GLfloat(dt);
						if(targetStrength<=0.05f)
							move*=2.5f;
						if(tipDist<=move||tipDist<1.0e-4f)
							{
							rdSquidFocusX=tipTargetX;
							rdSquidFocusY=tipTargetY;
							}
						else
							{
							rdSquidFocusX+=tdx/tipDist*move;
							rdSquidFocusY+=tdy/tipDist*move;
							}

						reactionField->setSquidWorm(squidWaterX,squidWaterY,rdSquidAnchorX,rdSquidAnchorY,rdSquidFocusX,rdSquidFocusY,tendrilWidth,rdSquidGrowthStrength);

						GLfloat grabDx=squidWaterX-rdSquidFocusX;
						GLfloat grabDy=squidWaterY-rdSquidFocusY;
						GLfloat grabDist=Math::sqrt(grabDx*grabDx+grabDy*grabDy);
						if(rdSquidGrowthStrength>=0.70f&&targetStrength>=0.70f&&grabDist<=interactionWidth*1.8f)
							rdSquidTargetTime+=dt*rdSquidGrowthStrength;
						else
							{
							rdSquidTargetTime-=dt*2.5;
							if(rdSquidTargetTime<0.0)
								rdSquidTargetTime=0.0;
							}

						if(rdSquidTargetTime>=1.0)
							{
							if(abyssGame->triggerWormCapture(squidTarget))
								rdSquidTargetTime=0.0;
							}
						}
					else
						{
						reactionField->setSquidTarget(0.0f,0.0f,1.0f,0.0f);
						rdSquidTargetIndex=-1;
						rdSquidTargetTime=0.0;
						rdSquidAnchorValid=false;
						rdSquidGrowthStrength=0.0f;
						}
				}
			else
					{
					if(reactionField!=0)
						reactionField->setSquidTarget(0.0f,0.0f,1.0f,0.0f);
					rdSquidTargetIndex=-1;
					rdSquidTargetTime=0.0;
					rdSquidAnchorValid=false;
					rdSquidGrowthStrength=0.0f;
					}

			/* Optional state dump for headless debugging (SARNDBOX_ABYSS_DEBUG=1): */
			static const bool abyssDebug=getenv("SARNDBOX_ABYSS_DEBUG")!=0;
		if(abyssDebug)
			{
			static double nextDump=0.0;
			if(now>=nextDump)
				{
				nextDump=now+2.0;
				std::cerr<<"[abyss t="<<now<<"]";
				for(int i=0;i<abyssGame->getNumCreatures();++i)
					{
					const AbyssGame::Creature& c=abyssGame->getCreature(i);
					std::cerr<<" #"<<i<<(c.species==0?" whale":" kraken")
					         <<" st="<<c.state
					         <<" ("<<c.x<<","<<c.y<<")"
					         <<" d="<<navField->getDistance(c.x,c.y)
					         <<" g="<<c.glow;
					}
				std::cerr<<std::endl;
				}
			}

		/* Fire a sonar ping (energy-wave burst) on a fight strike: */
		float pingNavX,pingNavY;
		if(abyssGame->pollSonarPing(pingNavX,pingNavY))
			{
			const WaterTable2::Box& dom=waterTable->getDomain();
			double wx=dom.min[0]+(double(pingNavX)+0.5)/double(navField->getWidth())*(dom.max[0]-dom.min[0]);
			double wy=dom.min[1]+(double(pingNavY)+0.5)/double(navField->getHeight())*(dom.max[1]-dom.min[1]);
			/* Catch shockwave (only if fistbump/shockwaves are enabled): */
			if(fistBumpEnabled&&shockwaveManager!=0)
				{
				FistBump::BumpEvent e;
				e.position=FistBump::Vec2(wx,wy);
				e.strength=0.8;
				e.time=now;
				shockwaveManager->spawn(e,now);
				}
			/* ...and the catch wipes the RD pattern in a radius (reforms via growth): */
			rdWipeAtWorld(wx,wy);
			}

		/* Convert live creatures from nav-grid to water-grid texel coordinates: */
			const Size& wts=waterTable->getSize();
			float navToWaterX=float(wts[0])/float(navField->getWidth());
			float navToWaterY=float(wts[1])/float(navField->getHeight());
			int numLive=abyssGame->getNumCreatures();
			int fightWhaleSlot=-1,fightKrakenSlot=-1;
			float fightPhase01=0.0f;
			for(int i=0;i<numLive&&crCount<8;++i)
				{
				const AbyssGame::Creature& c=abyssGame->getCreature(i);
				if(c.state==AbyssGame::WHALE_RESPAWN||c.state==AbyssGame::KRAKEN_RESPAWN)
					continue;
				if(c.species==0&&c.state==AbyssGame::WHALE_FIGHT)
					{
					fightWhaleSlot=crCount;
					fightPhase01=c.fightPhase;
					}
				else if(c.species==1&&c.state==AbyssGame::KRAKEN_FIGHT&&fightKrakenSlot<0)
					fightKrakenSlot=crCount;
				crPos[crCount][0]=c.x*navToWaterX;
				crPos[crCount][1]=c.y*navToWaterY;
				crPos[crCount][2]=c.heading;
			crPos[crCount][3]=c.animPhase;
			/* The species channel doubles as the whale jaw: 0..0.45 = whale with
			   mouthOpen = value/0.45; 1.0 = kraken. All shader species tests use
			   "< 0.5", so the encoding stays transparent to them. */
			crParam[crCount][0]=c.species==0?GLfloat(c.mouth*0.45f):GLfloat(1.0f);
			/* Whale renders 30% larger than its game scale (owner request 2026-07-14): */
			crParam[crCount][1]=abyssCreatureSize*c.scale*(c.species==0?1.3f:1.0f);
			crParam[crCount][2]=c.glow;
			crParam[crCount][3]=c.fightFlash;
			crExtra[crCount][0]=c.fightPhase;
			crExtra[crCount][1]=c.ingest;
				crExtra[crCount][2]=c.grapple;
				crExtra[crCount][3]=c.wormPressure;

				/* Sprite (bitmap flipbook) state for this creature. Keyed on the
				   raw creature index i (0..maxCreatures-1) so the animation phase
				   persists across frames. The shader clamps its sprite index to
				   [0,6]; maxCreatures==7 keeps crCount<=7 so every drawn creature
				   maps to a distinct sprite slot. */
				if(crCount<7&&i<7)
					{
					AbyssSprites::ClipId clip=AbyssSpriteAtlas::clipForState(c.state);
					/* Squid tentacle-snatch (feeding on school fish): grapple
					   pulses >0 while striking — play the attack clip. */
					if(c.species==1&&c.grapple>0.3f&&clip==AbyssSprites::KRAKEN_IDLE)
						clip=AbyssSprites::KRAKEN_ATTACK;

					/* Whale display roll: while calmly swimming, occasionally play
					   the attack (roll) clip at half speed — a lazy sideways roll
					   that bares the teeth without any behavior change. */
					float rollDt=float(Vrui::getFrameTime());
					float phaseScale=1.0f;
					if(c.species==0&&(c.state==AbyssGame::WHALE_WANDER||c.state==AbyssGame::WHALE_DESCEND))
						{
						if(abyssSprRollLeft[i]>0.0f)
							{
							abyssSprRollLeft[i]-=rollDt;
							clip=AbyssSprites::WHALE_ATTACK;
							phaseScale=0.7f; // brisk display roll (half speed read as 'shrunk')
							}
						else
							{
							abyssSprRollWait[i]-=rollDt;
							if(abyssSprRollWait[i]<=0.0f)
								{
								/* One half-speed pass through the 8-frame roll clip: */
								abyssSprRollLeft[i]=(1.0f/0.7f)*float(AbyssSprites::clips[AbyssSprites::WHALE_ATTACK].frameCount)/AbyssSprites::clips[AbyssSprites::WHALE_ATTACK].fps;
								abyssSprRollWait[i]=20.0f+float(std::rand()%25); // next roll in 20-44s
								}
							}
						}
					else
						abyssSprRollLeft[i]=0.0f; // fights/other states own the clip

					/* Rolled frames show the thin side profile; grow the
					   footprint slightly so the whale keeps its visual mass: */
					if(clip==AbyssSprites::WHALE_ATTACK)
						crParam[crCount][1]*=1.15f;

					if(abyssSprLastClip[i]!=int(clip))
						{
						/* State/clip change: restart the flipbook. */
						abyssSprPhase[i]=0.0f;
						abyssSprLastClip[i]=int(clip);
						}
					abyssSprPhase[i]=AbyssSpriteAtlas::advancePhase(abyssSprPhase[i],clip,rollDt*phaseScale);
					AbyssSprites::Frame rectA,rectB;
					float blend;
					AbyssSpriteAtlas::frameRects(clip,abyssSprPhase[i],rectA,rectB,blend);
					sprRectA[crCount][0]=rectA.u0; sprRectA[crCount][1]=rectA.v0; sprRectA[crCount][2]=rectA.u1; sprRectA[crCount][3]=rectA.v1;
					sprRectB[crCount][0]=rectB.u0; sprRectB[crCount][1]=rectB.v0; sprRectB[crCount][2]=rectB.u1; sprRectB[crCount][3]=rectB.v1;
					sprBlend[crCount]=blend;
					/* Dissolve ramps only during RESPAWN (death) states; drawn
					   creatures are filtered out of the RESPAWN states above, so
					   this stays solid for everything currently rendered. */
					sprDissolve[crCount]=1.0f;
					}

				++crCount;
				}

			/* Fight choreography (visual only, sprites path): anchor the kraken
			   at the whale's nose and have the whale eat it in exactly four
			   bites across the fight, melting a quarter of the kraken per bite
			   so it is fully consumed when AbyssGame resolves the fight. */
			if(abyssSpritesEnabled&&fightWhaleSlot>=0&&fightKrakenSlot>=0)
				{
				int w=fightWhaleSlot,k=fightKrakenSlot;
				float hd=crPos[w][2];
				float noseDist=crParam[w][1]*0.62f;
				float nx=crPos[w][0]+std::cos(hd)*noseDist;
				float ny=crPos[w][1]+std::sin(hd)*noseDist;
				/* Ease the kraken from its orbit onto the nose over the first
				   quarter of the fight (smoothstep): */
				float lock=fightPhase01*4.0f;
				if(lock>1.0f) lock=1.0f;
				lock=lock*lock*(3.0f-2.0f*lock);
				crPos[k][0]+= (nx-crPos[k][0])*lock;
				crPos[k][1]+= (ny-crPos[k][1])*lock;
				/* Kraken faces its attacker: */
				crPos[k][2]=std::atan2(crPos[w][1]-crPos[k][1],crPos[w][0]-crPos[k][0]);
				/* Whale bites exactly four times: drive the attack clip phase
				   deterministically from fight progress (4 full passes). */
				const AbyssSprites::Clip& ac=AbyssSprites::clips[AbyssSprites::WHALE_ATTACK];
				float t=fightPhase01*4.0f;
				AbyssSprites::Frame rA,rB;
				float bl;
				AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_ATTACK,t*float(ac.frameCount),rA,rB,bl);
				sprRectA[w][0]=rA.u0; sprRectA[w][1]=rA.v0; sprRectA[w][2]=rA.u1; sprRectA[w][3]=rA.v1;
				sprRectB[w][0]=rB.u0; sprRectB[w][1]=rB.v0; sprRectB[w][2]=rB.u1; sprRectB[w][3]=rB.v1;
				sprBlend[w]=bl;
				/* Each jaw snap (~55% through each pass) melts a quarter of the
				   kraken; the drop eases over the snap so chunks vanish smoothly. */
				float cyc=t-std::floor(t);
				float ss=(cyc-0.5f)/0.15f;
				if(ss<0.0f) ss=0.0f;
				if(ss>1.0f) ss=1.0f;
				ss=ss*ss*(3.0f-2.0f*ss);
				float bites=std::floor(t)+ss;
				if(bites>4.0f) bites=4.0f;
				sprDissolve[k]=1.0f-0.25f*bites;
				}
			int numFish=abyssGame->getNumFish();
			for(int i=0;i<numFish&&fishCount<24;++i)
				{
				const AbyssGame::Fish& f=abyssGame->getFish(i);
				fishPos[fishCount][0]=f.x*navToWaterX;
				fishPos[fishCount][1]=f.y*navToWaterY;
				fishPos[fishCount][2]=f.heading;
				fishPos[fishCount][3]=f.animPhase;
				fishParam[fishCount][0]=abyssCreatureSize*0.18f*f.scale;
				fishParam[fishCount][1]=f.glow;
				fishParam[fishCount][2]=0.0f;
				fishParam[fishCount][3]=0.0f;

				/* Ambient-fish sprite: stable species clip by slot (six ambient
				   clips AMB_FISH_GREEN..AMB_TURTLE = 5..10), single frame (no
				   crossfade for these short 3-frame cycles; the CPU steps the
				   phase). Phase keyed on the raw fish index i so it persists per
				   slot across frames (i==fishCount here — the loop never skips). */
				/* Schools are fish only (owner request 2026-07-14): alternate the
				   two fish species; rays/crabs left in the atlas for future use. */
				AbyssSprites::ClipId fclip=(i%2)==0?AbyssSprites::AMB_FISH_GREEN:AbyssSprites::AMB_FISH_BLUE;
				abyssFishSprPhase[i]=AbyssSpriteAtlas::advancePhase(abyssFishSprPhase[i],fclip,float(Vrui::getFrameTime()));
				/* Ping-pong the 3-frame cycle (0-1-2-1-...): these sheets are
				   authored around the neutral middle frame; straight looping
				   jump-cuts 2->0 and reads as flopping. */
				static const int pingpong3[4]={0,1,2,1};
				const AbyssSprites::Clip& fcl=AbyssSprites::clips[fclip];
				int fFrame=pingpong3[int(abyssFishSprPhase[i])%4];
				const AbyssSprites::Frame& frA=AbyssSprites::frames[fcl.firstFrame+fFrame];
				fishRect[fishCount][0]=frA.u0; fishRect[fishCount][1]=frA.v0;
				fishRect[fishCount][2]=frA.u1; fishRect[fishCount][3]=frA.v1;

				++fishCount;
				}

			/* --- Beach turtle (purely visual): swims, hauls out on dry sand
			   once in a while, rests, then returns. Uses a synthetic ambient
			   fish slot; the shader exempts that slot from the darkness gate
			   so the turtle stays visible ashore. Never touches water. */
			if(navField!=0&&fishCount<24)
				{
				double tdt=Vrui::getFrameTime();
				AbyssTurtleState& T=abyssTurtle;
				if(!abyssTurtleInit)
					{
					T.x=float(navField->getWidth())*0.5f;
					T.y=float(navField->getHeight())*0.5f;
					T.heading=0.7f;
					T.phase=0.0f;
					T.mode=0;
					T.timer=30.0;
					T.seekGuard=0.0;
					abyssTurtleInit=true;
					}
				const float TURTLE_SPEED=1.1f;
				float tmaxX=float(navField->getWidth()-1);
				float tmaxY=float(navField->getHeight()-1);
				if(T.mode==2)
					{
					/* Resting on the beach: frozen pose, count down, then head
					   back the way it came (standard guard lets it re-enter). */
					T.timer-=tdt;
					if(T.timer<=0.0)
						{
						T.heading+=3.14159265f;
						T.mode=0;
						T.timer=40.0+double(std::rand()%40);
						}
					}
				else
					{
					if(T.mode==0)
						{
						/* Swim: gentle meander, navigability-guarded. */
						T.timer-=tdt;
						if(T.timer<=0.0)
							{
							T.mode=1; /* time to find a beach */
							T.seekGuard=30.0;
							}
						else if((std::rand()%1000)<int(tdt*220.0))
							T.heading+=float(std::rand()%629-314)*0.002f;
						}
					else
						{
						/* Seeking shore: hold course until aground, then settle. */
						T.seekGuard-=tdt;
						if(T.seekGuard<=0.0)
							{
							T.mode=0; /* open water everywhere — swim on */
							T.timer=30.0;
							}
						}
					float tnx=T.x+std::cos(T.heading)*TURTLE_SPEED*float(tdt);
					float tny=T.y+std::sin(T.heading)*TURTLE_SPEED*float(tdt);
					if(tnx<1.0f) { tnx=1.0f; T.heading=3.14159265f-T.heading; }
					if(tnx>tmaxX-1.0f) { tnx=tmaxX-1.0f; T.heading=3.14159265f-T.heading; }
					if(tny<1.0f) { tny=1.0f; T.heading=-T.heading; }
					if(tny>tmaxY-1.0f) { tny=tmaxY-1.0f; T.heading=-T.heading; }
					bool nextNav=navField->isNavigable(tnx,tny);
					if(T.mode==1&&!nextNav)
						{
						/* Aground: crawl a body length up the beach and rest. */
						T.x=tnx;
						T.y=tny;
						float bx=T.x+std::cos(T.heading)*2.0f;
						float by=T.y+std::sin(T.heading)*2.0f;
						if(bx>1.0f&&bx<tmaxX-1.0f&&by>1.0f&&by<tmaxY-1.0f)
							{
							T.x=bx;
							T.y=by;
							}
						T.mode=2;
						T.timer=20.0+double(std::rand()%20);
						}
					else if(nextNav||!navField->isNavigable(T.x,T.y))
						{
						T.x=tnx;
						T.y=tny;
						T.phase=AbyssSpriteAtlas::advancePhase(T.phase,AbyssSprites::AMB_TURTLE,float(tdt));
						}
					else
						{
						/* Swimming and blocked: lazy turn away from the wall. */
						T.heading+=1.9f*float(tdt);
						}
					}
				/* Upload as a synthetic fish entry: */
				fishPos[fishCount][0]=T.x*navToWaterX;
				fishPos[fishCount][1]=T.y*navToWaterY;
				fishPos[fishCount][2]=T.heading;
				fishPos[fishCount][3]=T.phase;
				fishParam[fishCount][0]=abyssCreatureSize*0.34f;
				fishParam[fishCount][1]=0.4f;
				fishParam[fishCount][2]=1.0f; /* turtle marker (CPU-side bookkeeping) */
				fishParam[fishCount][3]=0.0f;
				static const int tpingpong3[4]={0,1,2,1};
				const AbyssSprites::Clip& tcl=AbyssSprites::clips[AbyssSprites::AMB_TURTLE];
				const AbyssSprites::Frame& tfrA=AbyssSprites::frames[tcl.firstFrame+tpingpong3[int(T.phase)%4]];
				fishRect[fishCount][0]=tfrA.u0; fishRect[fishCount][1]=tfrA.v0;
				fishRect[fishCount][2]=tfrA.u1; fishRect[fishCount][3]=tfrA.v1;
				turtleSlot=fishCount;
				++fishCount;
				}

			/* --- Circling gull shadows (purely visual: no water/terrain
			   interaction, never adds water). Self-contained orbit state; wts
			   gives the water-grid size for radius/center placement. --- */
				{
				float gridW=float(wts[0]);
				float gridH=float(wts[1]);
				float minDim=gridW<gridH?gridW:gridH;
				if(!abyssGullsInit)
					{
					for(int g=0;g<3;++g)
						{
						abyssGulls[g].cx=gridW*0.5f;
						abyssGulls[g].cy=gridH*0.5f;
						abyssGulls[g].radius=(0.17f+0.05f*float(g))*minDim; // 17..27% of grid
						abyssGulls[g].theta=float(g)*2.0943951f;            // 120 deg apart
						abyssGulls[g].omega=0.16f+0.06f*float(g);           // 0.16..0.28 rad/s
						abyssGulls[g].centerRadius=0.08f*minDim;
						abyssGulls[g].centerTheta=float(g)*2.1f;
						abyssGulls[g].centerOmega=0.02f+0.01f*float(g);     // slow center wander
						abyssGulls[g].scale=14.0f+2.0f*float(g);            // 14..18 cells
						abyssGulls[g].sprPhase=float(g)*3.0f;
						}
					abyssGullsInit=true;
					}
				float gdt=float(Vrui::getFrameTime());
				for(int g=0;g<3;++g)
					{
					AbyssGullState& gs=abyssGulls[g];
					gs.theta+=gs.omega*gdt;
					gs.centerTheta+=gs.centerOmega*gdt;
					float gx=gs.cx+gs.centerRadius*Math::cos(gs.centerTheta)+gs.radius*Math::cos(gs.theta);
					float gy=gs.cy+gs.centerRadius*Math::sin(gs.centerTheta)+gs.radius*Math::sin(gs.theta);
					// Heading = tangent of the actual path (orbit + center drift):
					float vx=-gs.centerRadius*gs.centerOmega*Math::sin(gs.centerTheta)-gs.radius*gs.omega*Math::sin(gs.theta);
					float vy= gs.centerRadius*gs.centerOmega*Math::cos(gs.centerTheta)+gs.radius*gs.omega*Math::cos(gs.theta);
					float heading=Math::atan2(vy,vx);
					gs.sprPhase=AbyssSpriteAtlas::advancePhase(gs.sprPhase,AbyssSprites::GULL,gdt);
					AbyssSprites::Frame grA,grB;
					float grBlend;
					AbyssSpriteAtlas::frameRects(AbyssSprites::GULL,gs.sprPhase,grA,grB,grBlend);
					gullPos[g][0]=gx; gullPos[g][1]=gy; gullPos[g][2]=heading; gullPos[g][3]=gs.scale;
					gullRect[g][0]=grA.u0; gullRect[g][1]=grA.v0; gullRect[g][2]=grA.u1; gullRect[g][3]=grA.v1;
					}
				gullCount=3;
				}
			}

	/* Advance the Physarum simulation (CPU-only; the GPU texture is refreshed
	   in display() via updateTexture()). Waits for the first readback to land
	   so elevation/water-depth aren't sampled as all-zero on startup. wtSize
	   is a constructor-local (Sandbox.cpp:854) - frame() reads the water
	   table's own size accessor instead, matching this codebase's existing
	   convention (see e.g. the `wts` local in Sandbox::rdWipeAtWorld). Placed
	   outside the abyss block above (and not gated on abyssEnabled) since the
	   overlay must keep running whether or not the abyss game is on - same
	   independence as the readback-scheduling block just below: */
	if(physarumField!=0&&physarumField->isEnabled()&&physarumBathymetryReady)
		{
		const Size& wts=waterTable->getSize();
		const GLfloat* reactionSnapshot=0;
		int reactionSnapW=0,reactionSnapH=0;
		if(reactionField!=0&&reactionField->isEnabled())
			reactionField->getReactionSnapshot(reactionSnapshot,reactionSnapW,reactionSnapH);
		physarumField->step(Vrui::getFrameTime(),
			physarumBathymetry,int(wts[0])-1,int(wts[1])-1,
			physarumWaterDepth,int(wts[0]),int(wts[1]),physarumTerrainChanged,
			crustBloomReady?crustBloomCPU:0,physarumCrustSuppress,
			reactionSnapshot,reactionSnapW,reactionSnapH,physarumSenseWeight);
		physarumTerrainChanged=false;

		/* Re-detect basin nodes on a slow tick (basins don't need per-frame
		   re-scanning - digging/filling happens on human timescales): */
		double now=Vrui::getApplicationTime();
		if(now>=physarumNextNodeScanTime)
			{
			physarumNextNodeScanTime=now+0.5;

			std::vector<Physarum::Basin> basins=Physarum::findBasins(
				physarumBathymetry,int(wts[0])-1,int(wts[1])-1,
				float(physarumNodeDepthThreshold),/*minCellCount*/4);

			std::vector<Physarum::Node> nodes;
			for(std::size_t i=0;i<basins.size();++i)
				{
				int cx=int(basins[i].centroid.x+0.5);
				int cy=int(basins[i].centroid.y+0.5);
				cx=cx<0?0:(cx>=int(wts[0])?int(wts[0])-1:cx);
				cy=cy<0?0:(cy>=int(wts[1])?int(wts[1])-1:cy);
				float waterHere=physarumWaterDepth[std::size_t(cy)*std::size_t(wts[0])+std::size_t(cx)];

				Physarum::Node n;
				n.pos=Physarum::Vec2{basins[i].centroid.x,basins[i].centroid.y};
				n.strength=basins[i].depth*(1.0+physarumNodeWaterAmplify*double(waterHere));
				nodes.push_back(n);
				}

			physarumField->setNodes(nodes);
			}
		}

	/* Throttled Physarum elevation + water-level readback (mirrors the abyss
	   bathymetry pattern - same GridRequest mechanism, own instance/buffers/
	   cadence so it doesn't collide with the abyss request): */
	if(physarumField!=0&&physarumField->isEnabled())
		{
		double now=Vrui::getApplicationTime();
		if(now>=physarumNextReadbackTime)
			{
			if(physarumGridRequest.requestGrids(physarumBathymetry,physarumWaterLevel,0,&Sandbox::physarumReadBackCallback,this))
				physarumNextReadbackTime=now+physarumReadbackInterval;
			}
		}

	/* Easter-egg watcher: evaluate a completed readback, then request the next one
	   on a slow cadence (same throttled GridRequest mechanism as the Physarum
	   readback above; eggEngine!=0 already implies waterTable!=0, so getSize() is
	   safe here). The drain in display() fills eggBathymetry/eggWaterDepth and
	   flags eggGridsFresh via eggReadBackCallback: */
	if(eggEngine!=0)
		{
		double now=Vrui::getApplicationTime();
		if(eggGridsFresh)
			{
			eggGridsFresh=false;
			const Size& wts=waterTable->getSize();
			Eggs::GridView elev;
			elev.width=int(wts[0])-1;
			elev.height=int(wts[1])-1;
			elev.data=eggBathymetry;
			Eggs::GridView depth;
			depth.width=int(wts[0]);
			depth.height=int(wts[1]);
			depth.data=eggWaterDepth;
			std::vector<Eggs::EggEvent> fired=eggEngine->evaluate(elev,&depth,now);
			for(std::vector<Eggs::EggEvent>::iterator fIt=fired.begin();fIt!=fired.end();++fIt)
				dispatchEggPayoff(*fIt);
			}
		if(now>=eggNextScanTime)
			{
			if(eggGridRequest.requestGrids(eggBathymetry,eggWaterLevel,0,&Sandbox::eggReadBackCallback,this))
				eggNextScanTime=now+eggScanInterval;
			}

		/* Payoff reverts / schedules (times 0.0 = inactive). Reverts restore the
		   CACHED live values, never hardcoded defaults; the whole block lives
		   inside if(eggEngine!=0) so the pulse scheduler can never run without an
		   engine. None of these add water. */
		if(eggVolcanoRevertTime>0.0&&now>=eggVolcanoRevertTime)
			{
			eggVolcanoRevertTime=0.0;
			if(crustField!=0)
				crustField->setBand(lastCrustBandCenter,lastCrustBandWidth);
			}
		if(eggFlatRevertTime>0.0&&now>=eggFlatRevertTime)
			{
			eggFlatRevertTime=0.0;
			for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
				if(rsIt->elevationColorMap!=0)
					rsIt->elevationColorMap->setColorCycling(lastColorCycleOnBeforeEgg,lastColorCycleSpeedBeforeEgg);
			}
		if(eggKrakenDespawnTime>0.0&&now>=eggKrakenDespawnTime)
			{
			eggKrakenDespawnTime=0.0;
			/* End the cameo: restore the whale count cached at cameo time (the
			   live count, so user-spawned whales survive) and let the ecology
			   re-manage krakens (update() drives numKrakens from deep-water
			   capacity). */
			if(abyssGame!=0)
				abyssGame->setCounts(eggPrevWhaleCount,0);
			}
		if(eggPulseCount>0&&now>=eggPulseNextTime)
			{
			const Size& psz=waterTable->getSize();
			int pgw=int(psz[0])-1,pgh=int(psz[1])-1;
			bool a=(eggPulseCount%2)==0;
			if(shockwaveManager!=0)
				shockwaveManager->spawn(makeEggBump(waterTable,a?eggPulseAx:eggPulseBx,a?eggPulseAy:eggPulseBy,pgw,pgh,0.4f),now,true); // waterless: visual ring only
			--eggPulseCount;
			eggPulseNextTime=now+1.0;
			}
		}

	/* Ambient reaction reseeding: on a long unattended loop the pattern settles
	   or decays, so once the interval has elapsed drop one fresh seed at a random
	   spot to keep it regenerating. Uses the real application clock (not a
	   per-frame counter) so the cadence is wall-clock steady regardless of frame
	   rate. Reaction only — this never adds water. */
	if(reactionField!=0&&reactionField->isEnabled()&&rdAutoSeed&&rdAutoSeedIntervalSec>0.0)
		{
		double now=Vrui::getApplicationTime();
		if(rdLastAutoSeedTime<0.0)
			rdLastAutoSeedTime=now; // Prime on the first frame; count the interval from here
		else if(now-rdLastAutoSeedTime>=rdAutoSeedIntervalSec)
			{
			reactionField->seedRandom(4.0f);
			rdLastAutoSeedTime=now;
			}
		}

	/* Update all surface renderers: */
	for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
		{
		rsIt->surfaceRenderer->setAnimationTime(Vrui::getApplicationTime());
		rsIt->surfaceRenderer->setShockwaves(swCount,swWaves,swColors,waveRingWidth);
		rsIt->surfaceRenderer->setShockwaveBasePlane(shockwaveBasePlaneVec4);
		rsIt->surfaceRenderer->setCreatures(crCount,crPos,crParam,crExtra);
		rsIt->surfaceRenderer->setFish(fishCount,fishPos,fishParam,fishRect);
		rsIt->surfaceRenderer->setCreatureSprites(crCount,abyssSpritesEnabled,sprRectA,sprRectB,sprBlend,sprDissolve);
		rsIt->surfaceRenderer->setGulls(gullCount,gullPos,gullRect);
		rsIt->surfaceRenderer->setTurtleSlot(turtleSlot);
		}
	
	/* Check if there is a control command on the control pipe: */
	if(controlPipeFd>=0)
		{
		/* Try reading a chunk of data (will fail with EAGAIN if no data due to non-blocking access): */
		char commandBuffer[1024];
		ssize_t readResult=read(controlPipeFd,commandBuffer,sizeof(commandBuffer)-1);
		if(readResult>0)
			{
			/* Append the new chunk to any partial line carried over from previous reads: */
			controlPipeCarry.append(commandBuffer,size_t(readResult));

			/* Extract all complete lines and keep the partial remainder for the next read: */
			std::string completeLines;
			std::string::size_type lastNewline=controlPipeCarry.rfind('\n');
			if(lastNewline!=std::string::npos)
				{
				completeLines=controlPipeCarry.substr(0,lastNewline+1);
				controlPipeCarry.erase(0,lastNewline+1);
				}
			else if(controlPipeCarry.size()>16384)
				{
				/* Protect against unbounded growth if the pipe never delivers a newline: */
				std::cerr<<"Discarding overlong control pipe input without a newline"<<std::endl;
				controlPipeCarry.clear();
				}

			/* Extract commands line-by-line: */
			const char* cPtr=completeLines.c_str();
			while(*cPtr!='\0')
				{
				/* Split the current line into tokens and skip empty lines: */
				std::vector<std::string> tokens=tokenizeLine(cPtr);
				if(tokens.empty())
					continue;
				
				/* Parse the command: */
				if(isToken(tokens[0],"snowLine"))
					{
					if(tokens.size()==2)
						{
						double snowLine=atof(tokens[1].c_str());
						if(snowLineSlider!=0)
							{
							/* Set the new value in the slider first to clamp it to the valid range: */
							snowLineSlider->setValue(snowLine);
							snowLine=snowLineSlider->getValue();
							}
						if(waterTable!=0)
							waterTable->setSnowLine(GLfloat(snowLine));
						}
					else
						std::cerr<<"Wrong number of arguments for snowLine control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"snowMelt"))
					{
					if(tokens.size()==2)
						{
						double snowMelt=atof(tokens[1].c_str());
						if(snowMeltSlider!=0)
							{
							/* Set the new value in the slider first to clamp it to the valid range: */
							snowMeltSlider->setValue(snowMelt);
							snowMelt=snowMeltSlider->getValue();
							}
						if(waterTable!=0)
							waterTable->setSnowMelt(GLfloat(snowMelt));
						}
					else
						std::cerr<<"Wrong number of arguments for snowMelt control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterSpeed"))
					{
					if(tokens.size()==2)
						{
						waterSpeed=atof(tokens[1].c_str());
						if(waterSpeedSlider!=0)
							waterSpeedSlider->setValue(waterSpeed);
						}
					else
						std::cerr<<"Wrong number of arguments for waterSpeed control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterMaxSteps"))
					{
					if(tokens.size()==2)
						{
						waterMaxSteps=atoi(tokens[1].c_str());
						if(waterMaxStepsSlider!=0)
							waterMaxStepsSlider->setValue(waterMaxSteps);
						}
					else
						std::cerr<<"Wrong number of arguments for waterMaxSteps control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterMode"))
					{
					if(tokens.size()==2)
						{
						if(isToken(tokens[1],"traditional"))
							{
							if(waterTable!=0)
								{
								waterTable->setMode(WaterTable2::Traditional);
								waterModeRadioBox->setSelectedToggle(0);
								}
							}
						else if(isToken(tokens[1],"engineering"))
							{
							if(waterTable!=0)
								{
								waterTable->setMode(WaterTable2::Engineering);
								waterModeRadioBox->setSelectedToggle(1);
								}
							}
						else
							std::cerr<<"Unknown water mode "<<tokens[1]<<" in waterMode control pipe command"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for waterMode control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterAttenuation"))
					{
					if(tokens.size()==2)
						{
						double attenuation=atof(tokens[1].c_str());
						if(waterTable!=0)
							waterTable->setAttenuation(GLfloat(1.0-attenuation));
						if(waterAttenuationSlider!=0)
							waterAttenuationSlider->setValue(attenuation);
						}
					else
						std::cerr<<"Wrong number of arguments for waterAttenuation control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterRoughness"))
					{
					if(tokens.size()==2)
						{
						double roughness=atof(tokens[1].c_str());
						if(propertyGridCreator!=0)
							propertyGridCreator->setRoughness(roughness);
						if(waterRoughnessSlider!=0)
							waterRoughnessSlider->setValue(roughness);
						}
					else
						std::cerr<<"Wrong number of arguments for waterRoughness control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"rainStrength"))
					{
					if(tokens.size()==2)
						{
						rainStrength=GLfloat(atof(tokens[1].c_str()));
						}
					else
						std::cerr<<"Wrong number of arguments for rainStrength control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterAbsorption"))
					{
					if(tokens.size()==2)
						{
						double absorption=atof(tokens[1].c_str());
						if(propertyGridCreator!=0)
							propertyGridCreator->setAbsorption(absorption);
						if(waterAbsorptionSlider!=0)
							waterAbsorptionSlider->setValue(absorption);
						}
					else
						std::cerr<<"Wrong number of arguments for waterAbsorption control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"evaporationRate"))
					{
					if(tokens.size()==2)
						{
						double evaporationRate=atof(tokens[1].c_str());
						if(waterTable!=0)
							waterTable->setWaterDeposit(evaporationRate);
						}
					else
						std::cerr<<"Wrong number of arguments for evaporationRate control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterColor"))
					{
					if(tokens.size()==4)
						{
						/* Parse RGB color values: */
						GLfloat waterColor[3];
						waterColor[0]=GLfloat(atof(tokens[1].c_str()));
						waterColor[1]=GLfloat(atof(tokens[2].c_str()));
						waterColor[2]=GLfloat(atof(tokens[3].c_str()));

						/* Set the water color on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->surfaceRenderer!=0)
								rsIt->surfaceRenderer->setWaterColor(waterColor);
						}
					else
						std::cerr<<"Wrong number of arguments for waterColor control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waterReflectionColor"))
					{
					if(tokens.size()==4)
						{
						/* Parse RGB color values: */
						GLfloat waterReflectionColor[3];
						waterReflectionColor[0]=GLfloat(atof(tokens[1].c_str()));
						waterReflectionColor[1]=GLfloat(atof(tokens[2].c_str()));
						waterReflectionColor[2]=GLfloat(atof(tokens[3].c_str()));

						/* Set the water reflection color on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->surfaceRenderer!=0)
								rsIt->surfaceRenderer->setWaterReflectionColor(waterReflectionColor);
						}
					else
						std::cerr<<"Wrong number of arguments for waterReflectionColor control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"colorCycle"))
					{
					if(tokens.size()==2||tokens.size()==3)
						{
						/* The first argument is the legacy enable flag (0/1) when it is exactly
						   0 or 1; any other value is a cycling speed for the newer speed[/decay]
						   forms. This keeps the live "colorCycle 0" / "colorCycle 1 <speed>"
						   commands (arcade buttons, docs) working unchanged: */
						if(isToken(tokens[1],"0")||isToken(tokens[1],"1"))
							{
							/* Legacy on/off form: colorCycle 0 disables (restoring the original
							   colors), colorCycle 1 [<speed>] cycles at a constant speed (1 if omitted): */
							int enable=atoi(tokens[1].c_str());
							float speed=tokens.size()==3?float(atof(tokens[2].c_str())):1.0f;
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								if(rsIt->elevationColorMap!=0)
									rsIt->elevationColorMap->setColorCycling(enable!=0,speed);
							/* Remember the live cycling state so a Flat egg payoff can revert to it (Task 9): */
							lastColorCycleOn=enable!=0;
							lastColorCycleSpeed=speed;
							}
						else if(tokens.size()==2)
							{
							/* colorCycle <speed>: constant cycling at that speed (no decay): */
							float speed=float(atof(tokens[1].c_str()));
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								if(rsIt->elevationColorMap!=0)
									rsIt->elevationColorMap->setColorCycling(true,speed);
							/* Remember the live cycling state so a Flat egg payoff can revert to it (Task 9): */
							lastColorCycleOn=true;
							lastColorCycleSpeed=speed;
							}
						else
							{
							/* colorCycle <speed> <decaySeconds>: start at a clamped speed, decay
							   linearly to a full stop, then leave the palette frozen: */
							float speed=float(atof(tokens[1].c_str()));
							if(speed<0.0f)
								speed=0.0f;
							if(speed>worldColorCycleMaxSpeed)
								speed=worldColorCycleMaxSpeed;
							float decaySeconds=float(atof(tokens[2].c_str()));
							if(decaySeconds<=0.0f)
								decaySeconds=worldColorCycleDecaySec;
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								if(rsIt->elevationColorMap!=0)
									rsIt->elevationColorMap->setColorCyclingDecay(speed,float(Vrui::getApplicationTime()),decaySeconds);
							}
						}
					else
						std::cerr<<"Wrong number of arguments for colorCycle control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"waveBurst"))
					{
					if(fistBumpEnabled&&shockwaveManager!=0&&waterTable!=0)
						{
						double str=1.0;
						if(tokens.size()>=2)
							str=atof(tokens[1].c_str());
						if(str<0.0)
							str=0.0;
						if(str>1.0)
							str=1.0;
						double now=Vrui::getApplicationTime();

						/* Sandbox center in the detection plane (elevation-map xy): use the water table domain center. */
						const WaterTable2::Box& dom=waterTable->getDomain();
						FistBump::BumpEvent e;
						e.position=FistBump::Vec2(0.5*(dom.min[0]+dom.max[0]),0.5*(dom.min[1]+dom.max[1]));
						e.strength=str;
						e.time=now;
						shockwaveManager->spawn(e,now);
						noteShadertoyFistBump(e);
						rdWipeAtWorld(e.position.x,e.position.y); // waveBurst also wipes RD
						}
					else
						std::cerr<<"waveBurst control pipe command ignored: fistbump feature disabled or water simulation off"<<std::endl;
					}
				else if(isToken(tokens[0],"heartsBurst"))
					{
					if(tokens.size()==1||tokens.size()==3)
						{
						if(shadertoyAdapter!=0&&waterTable!=0)
							{
							const WaterTable2::Box& dom=waterTable->getDomain();
							double wx=0.5*(dom.min[0]+dom.max[0]);
							double wy=0.5*(dom.min[1]+dom.max[1]);
							if(tokens.size()==3)
								{
								wx=atof(tokens[1].c_str());
								wy=atof(tokens[2].c_str());
								}
							fireHeartsPayoff(wx,wy,Vrui::getApplicationTime());
							}
						else
							std::cerr<<"heartsBurst control pipe command ignored: shadertoy adapter or water table not available"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for heartsBurst control pipe command (expected [<x> <y>])"<<std::endl;
					}
				else if(isToken(tokens[0],"addWater"))
					{
					if(tokens.size()>=2)
						{
						globalWaterRate+=GLfloat(atof(tokens[1].c_str()));
						if(globalWaterRate<-3.0f)
							globalWaterRate=-3.0f;
						if(globalWaterRate>3.0f)
							globalWaterRate=3.0f;
						}
					else
						std::cerr<<"Wrong number of arguments for addWater control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"addWaterGentle"))
					{
					if(tokens.size()>=2)
						{
						globalWaterRate+=GLfloat(atof(tokens[1].c_str()))*0.5f;
						if(globalWaterRate<-3.0f)
							globalWaterRate=-3.0f;
						if(globalWaterRate>3.0f)
							globalWaterRate=3.0f;
						}
					else
						std::cerr<<"Wrong number of arguments for addWaterGentle control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"colorMap"))
					{
					if(tokens.size()==2)
						{
						try
							{
							/* Update all height color maps: */
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								if(rsIt->elevationColorMap!=0)
									rsIt->elevationColorMap->load(tokens[1].c_str());
							}
						catch(const std::runtime_error& err)
							{
							std::cerr<<"Cannot read height color map "<<tokens[1]<<" due to exception "<<err.what()<<std::endl;
							}
						}
					else
						std::cerr<<"Wrong number of arguments for colorMap control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"worldLabel"))
					{
					if(tokens.size()>=2)
						{
						if(worldLabel!=0)
							{
							/* Re-assemble the label text from the remaining tokens: */
							std::string text=tokens[1];
							for(size_t i=2;i<tokens.size();++i)
								{
								text.push_back(' ');
								text+=tokens[i];
								}
							worldLabel->setString(text.c_str());

							/* Anchor the label at the top-right corner of the sandbox: */
							const GLLabel::Box::Vector& labelSize=worldLabel->getLabelSize();
							worldLabel->setOrigin(GLLabel::Box::Vector(worldLabelAnchor[0]-labelSize[0],worldLabelAnchor[1]-labelSize[1],worldLabelAnchor[2]));

							/* Show the overlay and restart its color cycle: */
							worldLabelEndTime=Vrui::getApplicationTime()+7.0;
							worldLabelPaletteIndex=-1;
							}
						}
					else
						{
						/* worldLabel without text hides the overlay: */
						worldLabelEndTime=0.0;
						}
					}
				else if(isToken(tokens[0],"worldReset"))
					{
					/* Controlled restart of all transient overlays for a fresh world; each
					   sub-step reuses the same lower-level op as its individual reset command
					   and is idempotent, so a world script can safely call this every time.
					   This never adds water (product rule: the app never adds water by itself): */
					/* Clear active shockwaves: */
					if(shockwaveManager!=0)
						shockwaveManager->reset();

					/* Disable and clear the reaction-diffusion overlay (rd off + rdClear): */
					if(reactionField!=0)
						{
						reactionField->setEnabled(false);
						reactionField->reset();
						}

					/* Disable and reset the crust bloom overlay (crust off + crustReset): */
					if(crustField!=0)
						{
						crustField->setEnabled(false);
						crustField->reset();
						}

					/* Disable and clear the physarum overlay (physarum off + physarumClear): */
					if(physarumField!=0)
						{
						physarumField->setEnabled(false);
						physarumField->clear();
						physarumTexStale=true;
						}

					/* Disable and reset the abyss game, and tell every surface renderer to
					   stop drawing creatures so no stale creatures linger (abyss off + abyssReset): */
					if(abyssGame!=0)
						{
						abyssEnabled=false;
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->surfaceRenderer!=0)
								rsIt->surfaceRenderer->setAbyssEnabled(false);
						abyssGame->reset();
						}

					/* Request a versioned water clear (applied per-context inside WaterTable2): */
					if(waterTable!=0)
						waterTable->requestClearWater();

					/* Clear the transient sculpt offset layer (same as sculptReset): */
					std::fill(sculptOffsets.begin(),sculptOffsets.end(),0.0f);
					sculptNonZero=false;
					++sculptVersion;
					if(sculptHaveFrame)
						depthImageRenderer->setDepthImage(sculptBaseFrame);
					}
				else if(isToken(tokens[0],"waterClear"))
					{
					/* Request a versioned water clear (applied per-context inside WaterTable2): */
					if(waterTable!=0)
						waterTable->requestClearWater();
					}
				else if(isToken(tokens[0],"heightMapPlane"))
					{
					if(tokens.size()==5)
						{
						/* Read the height map plane equation: */
						double hmp[4];
						for(int i=0;i<4;++i)
							hmp[i]=atof(tokens[1+i].c_str());
						Plane heightMapPlane=Plane(Plane::Vector(hmp),hmp[3]);
						heightMapPlane.normalize();
						
						/* Override the height mapping planes of all elevation color maps: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->elevationColorMap!=0)
								rsIt->elevationColorMap->calcTexturePlane(heightMapPlane);
						}
					else
						std::cerr<<"Wrong number of arguments for heightMapPlane control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"useContourLines"))
					{
					if(tokens.size()==2)
						{
						/* Parse the command parameter: */
						if(isToken(tokens[1],"on")||isToken(tokens[1],"off"))
							{
							/* Enable or disable contour lines on all surface renderers: */
							bool useContourLines=isToken(tokens[1],"on");
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								rsIt->surfaceRenderer->setDrawContourLines(useContourLines);
							}
						else
							std::cerr<<"Invalid parameter "<<tokens[1]<<" for useContourLines control pipe command"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for contourLineSpacing control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"contourLineSpacing"))
					{
					if(tokens.size()==2)
						{
						/* Parse the contour line distance: */
						GLfloat contourLineSpacing=GLfloat(atof(tokens[1].c_str()));
						
						/* Check if the requested spacing is valid: */
						if(contourLineSpacing>0.0f)
							{
							/* Override the contour line spacing of all surface renderers: */
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								rsIt->surfaceRenderer->setContourLineDistance(contourLineSpacing);
							}
						else
							std::cerr<<"Invalid parameter "<<contourLineSpacing<<" for contourLineSpacing control pipe command"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for contourLineSpacing control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"dippingBed"))
					{
					if(tokens.size()==2&&isToken(tokens[1],"off"))
						{
						/* Disable dipping bed rendering on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							rsIt->surfaceRenderer->setDrawDippingBed(false);
						}
					else if(tokens.size()==5)
						{
						/* Read the dipping bed plane equation: */
						GLfloat dbp[4];
						for(int i=0;i<4;++i)
							dbp[i]=GLfloat(atof(tokens[1+i].c_str()));
						SurfaceRenderer::Plane dippingBedPlane=SurfaceRenderer::Plane(SurfaceRenderer::Plane::Vector(dbp),dbp[3]);
						dippingBedPlane.normalize();
						
						/* Enable dipping bed rendering and set the dipping bed plane equation on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							{
							rsIt->surfaceRenderer->setDrawDippingBed(true);
							rsIt->surfaceRenderer->setDippingBedPlane(dippingBedPlane);
							}
						}
					else
						std::cerr<<"Wrong number of arguments for dippingBed control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"foldedDippingBed"))
					{
					if(tokens.size()==6)
						{
						/* Read the dipping bed coefficients: */
						GLfloat dbc[5];
						for(int i=0;i<5;++i)
							dbc[i]=GLfloat(atof(tokens[1+i].c_str()));
						
						/* Enable dipping bed rendering and set the dipping bed coefficients on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							{
							rsIt->surfaceRenderer->setDrawDippingBed(true);
							rsIt->surfaceRenderer->setDippingBedCoeffs(dbc);
							}
						}
					else
						std::cerr<<"Wrong number of arguments for foldedDippingBed control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"dippingBedThickness"))
					{
					if(tokens.size()==2)
						{
						/* Read the dipping bed thickness: */
						float dippingBedThickness=float(atof(tokens[1].c_str()));
						
						/* Set the dipping bed thickness on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							rsIt->surfaceRenderer->setDippingBedThickness(dippingBedThickness);
						}
					else
						std::cerr<<"Wrong number of arguments for dippingBedThickness control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"toy"))
					{
					if(tokens.size()==2&&(isToken(tokens[1],"on")||isToken(tokens[1],"off")))
						{
						if(shadertoyAdapter!=0)
							shadertoyAdapter->setEnabled(isToken(tokens[1],"on"));
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong argument for toy control pipe command (expected on|off)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyLoad"))
					{
					if(tokens.size()==2)
						{
						if(shadertoyAdapter!=0)
							shadertoyAdapter->setShaderName(tokens[1]);
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyLoad control pipe command (expected <stem>)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyReload"))
					{
					if(tokens.size()==1)
						{
						if(shadertoyAdapter!=0)
							shadertoyAdapter->reload();
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyReload control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"toyOpacity"))
					{
					if(tokens.size()==2)
						{
						if(shadertoyAdapter!=0)
							{
							float opacity=float(atof(tokens[1].c_str()));
							if(opacity<0.0f)
								opacity=0.0f;
							else if(opacity>1.0f)
								opacity=1.0f;
							shadertoyAdapter->setOpacity(opacity);
							}
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyOpacity control pipe command (expected <0..1>)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyElev"))
					{
					if(tokens.size()==3)
						{
						if(shadertoyAdapter!=0)
							{
							/* Values are in world units (== cm at the default
							   scaleFactor 100), matching rainStrength: */
							float elevMin=float(atof(tokens[1].c_str()));
							float elevMax=float(atof(tokens[2].c_str()));
							if(elevMax-elevMin>=0.1f)
								shadertoyAdapter->setElevationRange(elevMin,elevMax);
							else
								std::cerr<<"Invalid band for toyElev control pipe command (need max-min >= 0.1)"<<std::endl;
							}
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyElev control pipe command (expected <minCm> <maxCm>)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyBlend"))
					{
					if(tokens.size()==2)
						{
						if(shadertoyAdapter!=0)
							shadertoyAdapter->setBlendMode(parseToyBlendMode(tokens[1]));
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyBlend control pipe command (expected add|screen|mix|multiply|portal|softlight|warp)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyMouse"))
					{
					if(tokens.size()==2)
						{
						if(shadertoyAdapter!=0)
							shadertoyAdapter->setMouseMode(parseToyMouseMode(tokens[1]));
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyMouse control pipe command (expected center|cursor|hand|fist)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyChannel"))
					{
					if(tokens.size()==3)
						{
						if(shadertoyAdapter!=0)
							{
							int channel=atoi(tokens[1].c_str());
							if(channel>=0&&channel<4)
								shadertoyAdapter->setChannelSource(channel,parseToyChannelSource(tokens[2]));
							else
								std::cerr<<"Invalid channel "<<tokens[1]<<" for toyChannel control pipe command"<<std::endl;
							}
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyChannel control pipe command (expected <0..3> <source>)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyMask"))
					{
					if(tokens.size()==3)
						{
						if(shadertoyAdapter!=0)
							std::cerr<<"toyMask control pipe command not supported in v1"<<std::endl;
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyMask control pipe command (expected <low> <high>)"<<std::endl;
					}
				else if(isToken(tokens[0],"toyEvery"))
					{
					if(tokens.size()==2)
						{
						if(shadertoyAdapter!=0)
							{
							int renderEveryN=atoi(tokens[1].c_str());
							if(renderEveryN<1)
								renderEveryN=1;
							else if(renderEveryN>30)
								renderEveryN=30;
							shadertoyAdapter->setRenderEveryN((unsigned int)renderEveryN);
							}
						else
							std::cerr<<"shadertoy adapter not available (no water table)"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for toyEvery control pipe command (expected <1..30>)"<<std::endl;
					}
				else if(isToken(tokens[0],"crust"))
					{
					if(tokens.size()==2&&(isToken(tokens[1],"on")||isToken(tokens[1],"off")))
						{
						if(crustField!=0)
							crustField->setEnabled(isToken(tokens[1],"on"));
						}
					else
						std::cerr<<"Wrong argument for crust control pipe command (expected on|off)"<<std::endl;
					}
				else if(isToken(tokens[0],"crustReset"))
					{
					if(crustField!=0)
						crustField->reset();
					}
				else if(isToken(tokens[0],"crustBand"))
					{
					if(tokens.size()==3)
						{
						double centerCm=atof(tokens[1].c_str());
						double widthCm=atof(tokens[2].c_str());
						if(crustField!=0)
						{
							crustField->setBand(GLfloat(centerCm*crustCmScale),GLfloat(0.5*widthCm*crustCmScale));
							/* Cache the live band so a Volcano egg payoff reverts to it, not a default (Task 9): */
							lastCrustBandCenter=GLfloat(centerCm*crustCmScale);
							lastCrustBandWidth=GLfloat(0.5*widthCm*crustCmScale);
						}
						}
					else
						std::cerr<<"Wrong number of arguments for crustBand control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"crustBloomTime"))
					{
					if(tokens.size()==2)
						{
						if(crustField!=0)
							crustField->setBloomTime(float(atof(tokens[1].c_str())));
						}
					else
						std::cerr<<"Wrong number of arguments for crustBloomTime control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"crustDisturb"))
					{
					if(tokens.size()==2)
						{
						if(crustField!=0)
							crustField->setDisturbThreshold(GLfloat(atof(tokens[1].c_str())*crustCmScale));
						}
					else
						std::cerr<<"Wrong number of arguments for crustDisturb control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"crustSlimeSuppress"))
					{
					if(tokens.size()==2)
						{
						if(crustField!=0)
							crustField->setSlimeSuppress(GLfloat(atof(tokens[1].c_str())));
						}
					else
						std::cerr<<"Wrong number of arguments for crustSlimeSuppress control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"rd"))
					{
					/* rd on|off — run/freeze the reaction simulation (the last
					   pattern stays visible; use rdClear to wipe it): */
					if(tokens.size()==2&&(isToken(tokens[1],"on")||isToken(tokens[1],"off")))
						{
						if(reactionField!=0)
							reactionField->setEnabled(isToken(tokens[1],"on"));
						}
					else
						std::cerr<<"Wrong argument for rd control pipe command (expected on|off)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdSeed"))
					{
					/* rdSeed [<x> <y> [<radius>]] — seed at grid coordinates, or
					   at a random spot when called without arguments: */
					if(reactionField!=0)
						{
						GLfloat sr=4.0f;
						if(tokens.size()>=4)
							sr=GLfloat(atof(tokens[3].c_str()));
						if(tokens.size()>=3)
							{
							GLfloat sx=GLfloat(atof(tokens[1].c_str()));
							GLfloat sy=GLfloat(atof(tokens[2].c_str()));
							reactionField->seed(sx,sy,sr);
							}
						else
							reactionField->seedRandom(sr);
						}
					}
				else if(isToken(tokens[0],"rdClear"))
					{
					if(reactionField!=0)
						reactionField->reset();
					}
				else if(isToken(tokens[0],"rdRegime"))
					{
					/* rdRegime invert — swap feed/kill for every terrain band;
					   rdRegime custom f0 k0 f1 k1 f2 k2 — set explicit F/k pairs for the three bands: */
					if(tokens.size()==2&&isToken(tokens[1],"invert"))
						{
						if(reactionField!=0)
							reactionField->invertRegimes();
						}
					else if(tokens.size()==8&&isToken(tokens[1],"custom"))
						{
						if(reactionField!=0)
							{
							reactionField->setBandParams(0,GLfloat(atof(tokens[2].c_str())),GLfloat(atof(tokens[3].c_str())));
							reactionField->setBandParams(1,GLfloat(atof(tokens[4].c_str())),GLfloat(atof(tokens[5].c_str())));
							reactionField->setBandParams(2,GLfloat(atof(tokens[6].c_str())),GLfloat(atof(tokens[7].c_str())));
							}
						}
					else
						std::cerr<<"Wrong arguments for rdRegime control pipe command (expected invert | custom f0 k0 f1 k1 f2 k2)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdRestart"))
					{
					/* rdRestart <count> <radius> — clear the reaction texture (as rdClear) and
					   queue random seeds; count is clamped to the pending-seed ring (1..16).
					   A radius < 1 is a fraction of the smaller grid dimension (world scripts
					   use 0.025..0.040); a radius >= 1 is in grid cells like rdSeed's
					   (seedRandom clamps the upper bound to the grid): */
					if(tokens.size()==3)
						{
						if(reactionField!=0)
							{
							int count=atoi(tokens[1].c_str());
							if(count<1)
								count=1;
							if(count>16)
								count=16;
							GLfloat radius=GLfloat(atof(tokens[2].c_str()));
							if(radius>0.0f&&radius<1.0f)
								{
								const Size& rdSize=reactionField->getSize();
								radius*=GLfloat(rdSize[0]<rdSize[1]?rdSize[0]:rdSize[1]);
								}
							if(radius<1.0f)
								radius=1.0f;
							reactionField->reset();
							reactionField->seedRandom(count,radius);
							}
						}
					else
						std::cerr<<"Wrong number of arguments for rdRestart control pipe command (expected <count> <radius>)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdColor"))
					{
					/* rdColor bR bG bB rR rG rB aR aG aB — set the reaction overlay's
					   body/rim/accent colors (each channel clamped to [0,1]) on every surface renderer: */
					if(tokens.size()==10)
						{
						/* Parse and clamp the nine channels (body, rim, accent): */
						GLfloat rc[9];
						for(int i=0;i<9;++i)
							{
							rc[i]=GLfloat(atof(tokens[1+i].c_str()));
							if(rc[i]<0.0f)
								rc[i]=0.0f;
							if(rc[i]>1.0f)
								rc[i]=1.0f;
							}

						/* Set the reaction colors on all surface renderers: */
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->surfaceRenderer!=0)
								rsIt->surfaceRenderer->setReactionColors(rc,rc+3,rc+6);
						}
					else
						std::cerr<<"Wrong number of arguments for rdColor control pipe command (expected 9 RGB values)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdInvert"))
					{
					/* rdInvert — invert the reaction overlay's body/rim/accent colors
					   (1-c per channel) on every surface renderer: */
					if(tokens.size()==1)
						{
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->surfaceRenderer!=0)
								rsIt->surfaceRenderer->invertReactionColors();
						}
					else
						std::cerr<<"Wrong number of arguments for rdInvert control pipe command (expected none)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdRange"))
					{
					/* rdRange <lowCm> <highCm> — remap the pattern regimes across
					   a new terrain elevation band: */
					if(tokens.size()==3)
						{
						double lo=atof(tokens[1].c_str());
						double hi=atof(tokens[2].c_str());
						if(reactionField!=0&&hi>lo)
							reactionField->setElevationRange(GLfloat(lo*rdCmScale),GLfloat(hi*rdCmScale));
						}
					else
						std::cerr<<"Wrong number of arguments for rdRange control pipe command (expected <lowCm> <highCm>)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdSpeed"))
					{
					/* rdSpeed <substeps per frame> — pattern growth speed: */
					if(tokens.size()==2)
						{
						int steps=atoi(tokens[1].c_str());
						if(steps<1)
							steps=1;
						if(steps>64)
							steps=64;
						if(reactionField!=0)
							reactionField->setNumStepsPerFrame((unsigned int)steps);
						}
					else
						std::cerr<<"Wrong number of arguments for rdSpeed control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"rdTrailFeed"))
					{
					/* rdTrailFeed <w> — signed Physarum trail contribution to RD feed F: */
					if(tokens.size()==2)
						{
						if(reactionField!=0)
							{
							GLfloat w=GLfloat(atof(tokens[1].c_str()));
							if(w<-0.05f)
								w=-0.05f;
							else if(w>0.05f)
								w=0.05f;
							reactionField->setTrailFeed(w);
							}
						else
							std::cerr<<"rdTrailFeed unavailable: reaction field is not initialized"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for rdTrailFeed control pipe command (expected <w>)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdGraze"))
					{
					/* rdGraze <r> — Physarum trail suppression of RD activator V: */
					if(tokens.size()==2)
						{
						if(reactionField!=0)
							{
							GLfloat r=GLfloat(atof(tokens[1].c_str()));
							if(r<0.0f)
								r=0.0f;
							else if(r>0.25f)
								r=0.25f;
							reactionField->setTrailGraze(r);
							}
						else
							std::cerr<<"rdGraze unavailable: reaction field is not initialized"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for rdGraze control pipe command (expected <r>)"<<std::endl;
					}
				else if(isToken(tokens[0],"rdSnapshotEvery"))
					{
					/* rdSnapshotEvery <n> — CPU V-snapshot cadence in RD update frames: */
					if(tokens.size()==2)
						{
						if(reactionField!=0)
							{
							int n=atoi(tokens[1].c_str());
							if(n<1)
								n=1;
							else if(n>60)
								n=60;
							reactionField->setSnapshotEvery((unsigned int)n);
							}
						else
							std::cerr<<"rdSnapshotEvery unavailable: reaction field is not initialized"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for rdSnapshotEvery control pipe command (expected <n>)"<<std::endl;
					}
				else if(isToken(tokens[0],"ping"))
					{
					/* Liveness probe (bin/sandbox-watchdog.sh): reply quietly on stderr
					   so the heartbeat doesn't read as an error in the app log. */
					if(tokens.size()==2)
						std::cerr<<"pong "<<tokens[1]<<std::endl;
					else
						std::cerr<<"pong"<<std::endl;
					}
				else if(isToken(tokens[0],"physarum"))
					{
					/* physarum on|off */
					if(tokens.size()==2&&physarumField!=0)
						{
						physarumField->setEnabled(isToken(tokens[1],"on"));
						physarumTexStale=true;
						}
					else if(tokens.size()!=2)
						std::cerr<<"Wrong number of arguments for physarum control pipe command (expected on|off)"<<std::endl;
					}
				else if(isToken(tokens[0],"physarumClear"))
					{
					if(physarumField!=0)
						physarumField->clear();
					physarumTexStale=true;
					}
				else if(isToken(tokens[0],"physarumSeed"))
					{
					/* physarumSeed <x> <y> — manual test node at the given cell coordinates */
					if(tokens.size()==3&&physarumField!=0)
						{
						std::vector<Physarum::Node> nodes;
						Physarum::Node n;
						n.pos=Physarum::Vec2{atof(tokens[1].c_str()),atof(tokens[2].c_str())};
						n.strength=10.0;
						nodes.push_back(n);
						physarumField->setNodes(nodes);
						}
					else
						std::cerr<<"Wrong number of arguments for physarumSeed control pipe command (expected <x> <y>)"<<std::endl;
					}
				else if(isToken(tokens[0],"physarumSense"))
					{
					/* physarumSense <w> — signed steering weight for sensed RD V: */
					if(tokens.size()==2)
						{
						if(physarumField!=0)
							{
							physarumSenseWeight=atof(tokens[1].c_str());
							if(physarumSenseWeight<-4.0)
								physarumSenseWeight=-4.0;
							else if(physarumSenseWeight>4.0)
								physarumSenseWeight=4.0;
							}
						else
							std::cerr<<"physarumSense unavailable: physarum field is not initialized"<<std::endl;
						}
					else
						std::cerr<<"Wrong number of arguments for physarumSense control pipe command (expected <w>)"<<std::endl;
					}
				else if(isToken(tokens[0],"physarumPreset"))
					{
					/* physarumPreset [<0-3>] - cycle to the next slime personality, or jump to an explicit index */
					if(physarumField!=0)
						{
						static const struct { unsigned int agents; double sa,sd,turn,speed,dep,dec,dif; } P[4]=
							{
							{120000,0.50, 5.0,3.0, 5.0,1.4,0.30,0.90},
							{ 50000,0.35, 9.0,1.2, 7.0,0.7,0.90,0.20},
							{ 80000,0.90, 3.0,3.5, 3.0,1.6,0.35,1.20},
							{100000,1.20,12.0,5.0,10.0,0.5,1.40,0.25}
							};
						if(tokens.size()==2)
							physarumPresetIndex=atoi(tokens[1].c_str())&3;
						else
							physarumPresetIndex=(physarumPresetIndex+1)&3;
						physarumField->setLookParams(P[physarumPresetIndex].agents,P[physarumPresetIndex].sa,P[physarumPresetIndex].sd,
							P[physarumPresetIndex].turn,P[physarumPresetIndex].speed,P[physarumPresetIndex].dep,
							P[physarumPresetIndex].dec,P[physarumPresetIndex].dif);
						}
					}
				else if(isToken(tokens[0],"physarumColor")||isToken(tokens[0],"slimeColor"))
					{
					/* physarumColor yR yG yB mR mG mB */
					if(tokens.size()==7)
						{
						GLfloat pc[6];
						for(int i=0;i<6;++i)
							{
							pc[i]=GLfloat(atof(tokens[1+i].c_str()));
							if(pc[i]<0.0f)
								pc[i]=0.0f;
							if(pc[i]>1.0f)
								pc[i]=1.0f;
							}
						for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
							if(rsIt->surfaceRenderer!=0)
								rsIt->surfaceRenderer->setPhysarumColors(pc,pc+3);
						}
					else
						std::cerr<<"Wrong number of arguments for physarumColor control pipe command (expected 6 RGB values)"<<std::endl;
					}
				else if(isToken(tokens[0],"physarumCrustSuppress")||isToken(tokens[0],"crustSuppress"))
					{
					if(tokens.size()==2)
						physarumCrustSuppress=atof(tokens[1].c_str());
					else
						std::cerr<<"Wrong number of arguments for physarumCrustSuppress control pipe command"<<std::endl;
					}
				else if(isToken(tokens[0],"abyss"))
					{
					if(tokens.size()==2&&(isToken(tokens[1],"on")||isToken(tokens[1],"off")))
						{
						if(abyssGame!=0)
							{
							abyssEnabled=isToken(tokens[1],"on");
							for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
								if(rsIt->surfaceRenderer!=0)
									rsIt->surfaceRenderer->setAbyssEnabled(abyssEnabled);
							}
						else
							std::cerr<<"abyss control pipe command ignored: water simulation off"<<std::endl;
						}
					else
						std::cerr<<"Wrong argument for abyss control pipe command (expected on|off)"<<std::endl;
					}
				else if(isToken(tokens[0],"abyssSprites"))
					{
					/* Toggle the sprite (bitmap flipbook) creature path vs. the
					   legacy SDF silhouettes. Default ON in this branch. */
					if(tokens.size()==2&&(isToken(tokens[1],"on")||isToken(tokens[1],"off")))
						abyssSpritesEnabled=isToken(tokens[1],"on");
					else
						std::cerr<<"Wrong argument for abyssSprites control pipe command (expected on|off)"<<std::endl;
					}
				else if(isToken(tokens[0],"abyssReset"))
					{
					if(abyssGame!=0)
						abyssGame->reset();
					}
				else if(isToken(tokens[0],"whaleControl"))
					{
					/* whaleControl <dx> <dy> — joystick steer for the whale; holds
					   it in manual mode briefly (see AbyssGame), then autonomous. */
					if(tokens.size()==3)
						{
						if(abyssGame!=0)
							abyssGame->setWhaleControl(float(atof(tokens[1].c_str())),
							    float(atof(tokens[2].c_str())));
						}
					else
						std::cerr<<"Wrong number of arguments for whaleControl (expected <dx> <dy>)"<<std::endl;
					}
				else if(isToken(tokens[0],"abyssSeaLevel"))
					{
					if(tokens.size()>=2&&tokens.size()<=3)
						{
						if(navField!=0)
							{
							abyssSeaLevel=atof(tokens[1].c_str())*crustCmScale;
							if(tokens.size()==3)
								abyssWhaleDraft=atof(tokens[2].c_str())*crustCmScale;
							navField->setSeaLevel(float(abyssSeaLevel),float(abyssWhaleDraft));
							}
						}
					else
						std::cerr<<"Wrong number of arguments for abyssSeaLevel control pipe command (expected <seaLevelCm> [<whaleDraftCm>])"<<std::endl;
					}
				else if(isToken(tokens[0],"spawnWhale"))
					{
					if(abyssGame!=0)
						abyssGame->spawnWhale();
					}
				else if(isToken(tokens[0],"spawnKraken"))
					{
					if(abyssGame!=0)
						abyssGame->spawnKraken();
					}
				else if(isToken(tokens[0],"sculptAt"))
					{
					/* sculptAt <px> <py> <deltaCm> [radiusCm] — one brush dab in
					   depth-image pixel coordinates (positive delta raises): */
					if(tokens.size()>=4&&tokens.size()<=5)
						{
						double px=atof(tokens[1].c_str());
						double py=atof(tokens[2].c_str());
						double deltaCm=atof(tokens[3].c_str());
						double radius=tokens.size()==5?atof(tokens[4].c_str())*crustCmScale:sandBrushRadius;
						applyBrush(px,py,radius*sculptPxPerWorld,-deltaCm*crustCmScale*sculptRawPerWorld);
						}
					else
						std::cerr<<"Wrong number of arguments for sculptAt control pipe command (expected <px> <py> <deltaCm> [<radiusCm>])"<<std::endl;
					}
				else if(isToken(tokens[0],"sculptReset"))
					{
					/* Clear the sculpt offset layer: */
					std::fill(sculptOffsets.begin(),sculptOffsets.end(),0.0f);
					sculptNonZero=false;
					++sculptVersion;
					/* Push the un-sculpted base frame back to the renderer: */
					if(sculptHaveFrame)
						depthImageRenderer->setDepthImage(sculptBaseFrame);
					}
				else if(isToken(tokens[0],"eggs"))
					{
					/* eggs on|off — enable/disable every egg predicate at once */
					if(tokens.size()==2&&eggEngine!=0)
						for(int i=0;i<Eggs::NumEggs;++i)
							eggEngine->setEnabled(Eggs::EggId(i),isToken(tokens[1],"on"));

					/* eggs on|off <id> — enable/disable a single egg predicate */
					else if(tokens.size()==3&&eggEngine!=0&&(isToken(tokens[1],"on")||isToken(tokens[1],"off")))
						{
						int id=atoi(tokens[2].c_str());
						if(id>=0&&id<Eggs::NumEggs)
							eggEngine->setEnabled(Eggs::EggId(id),isToken(tokens[1],"on"));
						}

					/* eggs only <id> — enable exactly one egg predicate, disable the rest */
					else if(tokens.size()==3&&eggEngine!=0&&isToken(tokens[1],"only"))
						{
						int id=atoi(tokens[2].c_str());
						if(id>=0&&id<Eggs::NumEggs)
							for(int i=0;i<Eggs::NumEggs;++i)
								eggEngine->setEnabled(Eggs::EggId(i),i==id);
						}
					}
				else if(isToken(tokens[0],"eggStatus"))
					{
					/* eggStatus — log each egg's lifecycle state */
					if(eggEngine!=0)
						{
						static const char* names[Eggs::NumEggs]={"Volcano","TwinPeaks","Lagoon","Flat","DeepDig"};
						for(int i=0;i<Eggs::NumEggs;++i)
							Misc::formattedLogNote("Sandbox: egg %s: %s",names[i],eggEngine->stateName(Eggs::EggId(i)));
						}
					}
				else if(isToken(tokens[0],"eggFire"))
					{
					/* eggFire <id> — manually dispatch an egg's payoff for testing */
					if(tokens.size()==2&&eggEngine!=0)
						{
						int id=atoi(tokens[1].c_str());
						if(id>=0&&id<Eggs::NumEggs)
							{
							Eggs::EggEvent e;
							e.id=Eggs::EggId(id);
							e.x=320.0f; e.y=240.0f; e.x2=e.y2=0.0f; e.value=e.value2=0.0f;
							dispatchEggPayoff(e);
							}
						}
					}
				else
					std::cerr<<"Unrecognized control pipe command "<<tokens[0]<<std::endl;
				}
			}
		}
	
	/* Animate the world-name overlay's high-contrast color cycle while it is visible: */
	if(worldLabel!=0&&worldLabelEndTime>Vrui::getApplicationTime())
		{
		/* High-contrast foreground-on-background pairs the overlay cycles through: */
		static const GLfloat labelPalettes[6][6]=
			{
			{1.0f,1.0f,1.0f, 0.0f,0.0f,0.0f}, // white on black
			{0.0f,0.0f,0.0f, 1.0f,1.0f,0.0f}, // black on yellow
			{1.0f,1.0f,0.0f, 0.0f,0.0f,0.5f}, // yellow on navy
			{0.0f,0.0f,0.0f, 1.0f,1.0f,1.0f}, // black on white
			{0.0f,1.0f,1.0f, 0.0f,0.0f,0.0f}, // cyan on black
			{1.0f,0.0f,1.0f, 0.0f,0.0f,0.0f}  // magenta on black
			};
		int paletteIndex=int(Math::floor(Vrui::getApplicationTime()/0.6))%6;
		if(paletteIndex!=worldLabelPaletteIndex)
			{
			worldLabelPaletteIndex=paletteIndex;
			const GLfloat* pal=labelPalettes[paletteIndex];
			worldLabel->setForeground(GLColor<GLfloat,4>(pal[0],pal[1],pal[2],1.0f));
			worldLabel->setBackground(GLColor<GLfloat,4>(pal[3],pal[4],pal[5],1.0f));
			}
		}

	if(frameRateTextField!=0&&Vrui::getWidgetManager()->isVisible(waterControlDialog))
		{
		/* Update the frame rate display: */
		frameRateTextField->setValue(1.0/Vrui::getCurrentFrameTime());
		}
	
	/* Keep the Vrui main loop ticking even when no new camera frame is driving
	   requestUpdate() (paused, a recorded/synth stream has reached its end, or
	   the source hardware stalls) -- otherwise Vrui's event loop blocks in
	   select() with no timeout until an unrelated X event (e.g. mouse motion)
	   wakes it, which looks like the whole application freezing solid
	   (this also keeps the world-label color cycle animating): */
	Vrui::scheduleUpdate(Vrui::getApplicationTime()+1.0/30.0);

	/* Upload the slime texture in display() only when it can have changed: it is
	   static while disabled, but needs one upload after a toggle or clear: */
	physarumUpload=physarumField!=0&&(physarumField->isEnabled()||physarumTexStale);
	physarumTexStale=false;
	}

void Sandbox::display(GLContextData& contextData) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);
	
	/* Create a texture tracker: */
	TextureTracker textureTracker;
	
	/* Get the rendering settings for this window: */
	const Vrui::DisplayState& ds=Vrui::getDisplayState(contextData);
	const Vrui::VRWindow* window=ds.window;
	int windowIndex;
	for(windowIndex=0;windowIndex<Vrui::getNumWindows()&&window!=Vrui::getWindow(windowIndex);++windowIndex)
		;
	const RenderSettings& rs=windowIndex<int(renderSettings.size())?renderSettings[windowIndex]:renderSettings.back();
	
	/* Check if the water simulation state needs to be updated: */
	if(waterTable!=0&&dataItem->waterTableTime!=Vrui::getApplicationTime())
		{
		/* Retrieve a potential pending grid read-back request: */
		GridRequest::Request request=gridRequest.getRequest();
		
		/* Update the water table's bathymetry grid: */
		waterTable->updateBathymetry(contextData,textureTracker);
		
		/* Check if the grid request is active and wants bathymetry data: */
		if(request.isActive()&&request.bathymetryBuffer!=0)
			{
			/* Read back the current bathymetry grid: */
			waterTable->readBathymetryTexture(contextData,textureTracker,request.bathymetryBuffer);
			}
		
		/* Update the water simulation property grid: */
		propertyGridCreator->updatePropertyGrid(contextData,textureTracker);
		
		/* Run the water flow simulation's main pass: */
		GLfloat totalTimeStep=GLfloat(Vrui::getFrameTime()*waterSpeed);
		
		/* Start the per-frame benchmark timer; one line per frame is printed if the SARNDBOX_BENCH environment variable is set: */
		static const bool bench=getenv("SARNDBOX_BENCH")!=0;
		/* The "ran out of time" diagnostic below prints once per frame whenever the water sim
		   can't keep up, which floods stdout during a live show; gate it behind an env var
		   (mirrors the SARNDBOX_BENCH pattern above) so it stays quiet unless explicitly asked for: */
		static const bool reportWaterOverrun=getenv("SARNDBOX_WATER_OVERRUN")!=0;
		Realtime::TimePointMonotonic benchTimer;
		
		unsigned int numSteps=0;
		GLfloat safeStepSize=0.0f;
		while(numSteps<waterMaxSteps&&totalTimeStep>1.0e-8f)
			{
			GLfloat timeStep;
			if(waterTable->getAmortizeCfl()&&numSteps>0)
				{
				/* Amortize the CFL measurement: re-use the stable step size measured by this frame's first sub-step instead of re-measuring, and stalling the GL pipeline on a 1x1 glReadPixels, on every sub-step. */
				/* The 0.8 safety margin guards against conditions changing mid-frame (water added by rain, hands, or shockwaves between sub-steps can locally increase wave speed and shrink the stable step size); clamping to the remaining time budget keeps the total simulated time per frame unchanged: */
				waterTable->setMaxStepSize(Math::min(safeStepSize,totalTimeStep));
				timeStep=waterTable->runSimulationStep(true,contextData,textureTracker);
				}
			else
				{
				/* Run with a self-determined time step to maintain stability: */
				waterTable->setMaxStepSize(totalTimeStep);
				timeStep=waterTable->runSimulationStep(false,contextData,textureTracker);
				
				/* Remember the measured stable step size, with a safety margin, for subsequent amortized sub-steps: */
				safeStepSize=timeStep*0.8f;
				}
			totalTimeStep-=timeStep;
			++numSteps;
			}
		
		if(bench)
			{
			/* Print a machine-parseable benchmark line for this frame; leftover>0.0 means the simulation ran out of time: */
			static unsigned long benchFrame=0;
			double elapsed(benchTimer.setAndDiff());
			std::cerr<<"BENCH frame="<<benchFrame<<" ms="<<elapsed*1000.0<<" steps="<<numSteps<<" leftover="<<totalTimeStep<<std::endl;
			++benchFrame;
			}
		else if(reportWaterOverrun&&totalTimeStep>1.0e-8f)
			std::cout<<"Ran out of time by "<<totalTimeStep<<std::endl;
		
		/* Check if the grid request is active and wants water level data: */
		if(request.isActive()&&request.waterLevelBuffer!=0)
			{
			/* Read back the current water level grid: */
			waterTable->readQuantityTexture(contextData,textureTracker,GL_RED,request.waterLevelBuffer);
			}
		
		/* Check if the grid request is active and wants snow height data: */
		if(request.isActive()&&request.snowHeightBuffer!=0)
			{
			/* Read back the current snow height grid: */
			waterTable->readSnowTexture(contextData,textureTracker,request.snowHeightBuffer);
			}
		
		/* Finish an active grid request: */
		if(request.isActive())
			request.complete();

		/* Advance the crust bloom ("sparkling crustaceans") overlay using the real frame time: */
		if(crustField!=0)
			crustField->runSteps(contextData,textureTracker,GLfloat(Vrui::getFrameTime()));

		/* Throttled crust-bloom readback for crust->slime CPU suppression. */
		if(crustField!=0&&physarumField!=0&&physarumField->isEnabled()&&crustBloomCPU!=0)
			{
			double now=Vrui::getApplicationTime();
			if(now>=crustBloomNextReadTime)
				{
				crustField->bindStateTexture(contextData,textureTracker,false);
				glGetTexImage(GL_TEXTURE_RECTANGLE_ARB,0,GL_RED,GL_FLOAT,crustBloomCPU);
				glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
				crustBloomReady=true;
				crustBloomNextReadTime=now+physarumReadbackInterval;
				}
			}

		/* Advance the reaction-diffusion overlay (reads fresh bathymetry and water): */
		if(reactionField!=0)
			reactionField->runSteps(contextData,textureTracker,physarumField!=0&&physarumField->isEnabled()&&physarumSenseWeight!=0.0); // CPU snapshot only feeds slime sensing

		/* Upload the Physarum overlay's CPU-simulated trail state for this context: */
		if(physarumUpload)
			physarumField->updateTexture(contextData);

		/* Mark the water simulation state as up-to-date for this frame: */
		dataItem->waterTableTime=Vrui::getApplicationTime();
		}

	/* Drain the Physarum grid request (own instance, same pattern as gridRequest above): */
	if(waterTable!=0)
		{
		GridRequest::Request request=physarumGridRequest.getRequest();
		if(request.isActive()&&request.bathymetryBuffer!=0)
			waterTable->readBathymetryTexture(contextData,textureTracker,request.bathymetryBuffer);
		if(request.isActive()&&request.waterLevelBuffer!=0)
			waterTable->readQuantityTexture(contextData,textureTracker,GL_RED,request.waterLevelBuffer);
		if(request.isActive())
			{
			request.complete();
			physarumTerrainChanged=true; // A fresh readback just landed; the cached walkability mask must be rebuilt on the next step()

			/* physarumWaterLevel just got refreshed with the raw water SURFACE height
			   (bathymetry+depth; see SurfaceAddWaterColor.fs), not depth. Convert it into
			   physarumWaterDepth by subtracting the interpolated bathymetry at each cell
			   (4-vertex average, same convention as Physarum::Sim::sampleElevation), clamped
			   so dry cells never read as negative depth: */
			const Size& wts=waterTable->getSize();
			int W=int(wts[0]),H=int(wts[1]),eW=W-1,eH=H-1;
			for(int y=0;y<H;++y)
				for(int x=0;x<W;++x)
					{
					int ix=x; if(ix<0)ix=0; else if(ix>=eW)ix=eW-1;
					int iy=y; if(iy<0)iy=0; else if(iy>=eH)iy=eH-1;
					int x0=ix>0?ix-1:0,x1=ix,y0=iy>0?iy-1:0,y1=iy;
					double b=0.25*(double(physarumBathymetry[y0*eW+x0])+double(physarumBathymetry[y0*eW+x1])
					              +double(physarumBathymetry[y1*eW+x0])+double(physarumBathymetry[y1*eW+x1]));
					double depth=double(physarumWaterLevel[std::size_t(y)*std::size_t(W)+std::size_t(x)])-b;
					if(depth<0.0)depth=0.0;
					physarumWaterDepth[std::size_t(y)*std::size_t(W)+std::size_t(x)]=float(depth);
					}
			}
		}

	/* Drain the easter-egg grid request (own instance; a deliberate verbatim clone
	   of the Physarum drain above, with eggReadBackCallback flagging eggGridsFresh
	   in place of the Physarum terrain-changed bookkeeping): */
	if(waterTable!=0)
		{
		GridRequest::Request request=eggGridRequest.getRequest();
		if(request.isActive()&&request.bathymetryBuffer!=0)
			waterTable->readBathymetryTexture(contextData,textureTracker,request.bathymetryBuffer);
		if(request.isActive()&&request.waterLevelBuffer!=0)
			waterTable->readQuantityTexture(contextData,textureTracker,GL_RED,request.waterLevelBuffer);
		if(request.isActive())
			{
			request.complete(); // Fires eggReadBackCallback, which sets eggGridsFresh=true

			/* eggWaterLevel just got refreshed with the raw water SURFACE height
			   (bathymetry+depth), not depth. Convert it into eggWaterDepth by
			   subtracting the interpolated bathymetry at each cell (4-vertex average),
			   clamped so dry cells never read as negative depth: */
			const Size& wts=waterTable->getSize();
			int W=int(wts[0]),H=int(wts[1]),eW=W-1,eH=H-1;
			for(int y=0;y<H;++y)
				for(int x=0;x<W;++x)
					{
					int ix=x; if(ix<0)ix=0; else if(ix>=eW)ix=eW-1;
					int iy=y; if(iy<0)iy=0; else if(iy>=eH)iy=eH-1;
					int x0=ix>0?ix-1:0,x1=ix,y0=iy>0?iy-1:0,y1=iy;
					double b=0.25*(double(eggBathymetry[y0*eW+x0])+double(eggBathymetry[y0*eW+x1])
					              +double(eggBathymetry[y1*eW+x0])+double(eggBathymetry[y1*eW+x1]));
					double depth=double(eggWaterLevel[std::size_t(y)*std::size_t(W)+std::size_t(x)])-b;
					if(depth<0.0)depth=0.0;
					eggWaterDepth[std::size_t(y)*std::size_t(W)+std::size_t(x)]=float(depth);
					}
			}
		}

	/* Check if rendering is suspended due to a property grid creation request: */
	if(propertyGridCreator==0||!propertyGridCreator->isRequestActive())
		{
		/* Calculate the projection matrix: */
		PTransform projection=ds.projection;
		if(rs.fixProjectorView&&rs.projectorTransformValid)
			{
			/* Use the projector transformation instead: */
			projection=rs.projectorTransform;
			
			/* Multiply with the inverse modelview transformation so that lighting still works as usual: */
			projection*=Geometry::invert(ds.modelviewNavigational);
			}
		
		if(rs.hillshade)
			{
			/* Set the surface material: */
			glMaterial(GLMaterialEnums::FRONT,rs.surfaceMaterial);
			}

		if(shadertoyAdapter!=0)
			{
			updateShadertoyMouseFromInputs();
			shadertoyAdapter->renderFrame(contextData,textureTracker,Vrui::getApplicationTime(),float(Vrui::getFrameTime()));
			}
		
		/* Render the surface in a single pass: */
		rs.surfaceRenderer->renderSinglePass(ds.viewport,projection,ds.modelviewNavigational,contextData,textureTracker);
		
		if(rs.waterRenderer!=0)
			{
			/* Draw the water surface: */
			glMaterialAmbientAndDiffuse(GLMaterialEnums::FRONT,GLColor<GLfloat,4>(0.0f,0.5f,0.8f));
			glMaterialSpecular(GLMaterialEnums::FRONT,GLColor<GLfloat,4>(1.0f,1.0f,1.0f));
			glMaterialShininess(GLMaterialEnums::FRONT,64.0f);
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
			rs.waterRenderer->render(projection,ds.modelviewNavigational,contextData,textureTracker);
			glDisable(GL_BLEND);
			}
		
		/* Uninstall any remaining shader programs: */
		glUseProgramObjectARB(0);

		/* Draw the world-name overlay in the top-right corner of the sandbox: */
		if(worldLabel!=0&&worldLabelEndTime>Vrui::getApplicationTime())
			{
			glPushAttrib(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_ENABLE_BIT);
			glDisable(GL_DEPTH_TEST);
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

			/* Disable lighting and re-sync the light tracker so the label uses its unlit shader and keeps its full-contrast colors: */
			glDisable(GL_LIGHTING);
			contextData.getLightTracker()->update();

			/* Render through the same projection as the surface so the label lands on the calibrated sandbox area: */
			glMatrixMode(GL_PROJECTION);
			glPushMatrix();
			glLoadMatrix(projection);
			glMatrixMode(GL_MODELVIEW);
			glPushMatrix();
			glLoadMatrix(ds.modelviewNavigational);

			/* Draw the label in baseplane space: */
			glMultMatrix(Geometry::invert(boxTransform));
			worldLabel->draw(contextData);

			glMatrixMode(GL_PROJECTION);
			glPopMatrix();
			glMatrixMode(GL_MODELVIEW);
			glPopMatrix();
			glPopAttrib();

			/* Re-sync the light tracker after lighting was restored: */
			contextData.getLightTracker()->update();
			}

		/* Call the remote server's render method: */
		if(remoteServer!=0)
			remoteServer->glRenderAction(projection,ds.modelviewNavigational,contextData);
		}
	else
		{
		/* Draw a white rectangle overlaying the entire viewport: */
		glPushAttrib(GL_ENABLE_BIT|GL_POLYGON_BIT);
		glDisable(GL_LIGHTING);
		glFrontFace(GL_CCW);
		glCullFace(GL_BACK);
		
		glPushMatrix();
		glLoadIdentity();
		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadIdentity();
		
		/* Disable any shader programs: */
		glUseProgramObjectARB(0);
		
		glBegin(GL_QUADS);
		glColor3f(1.0f,1.0f,1.0f);
		glVertex3i(-1,-1,-1);
		glVertex3i( 1,-1,-1);
		glVertex3i( 1, 1,-1);
		glVertex3i(-1, 1,-1);
		glEnd();
		
		glPopMatrix();
		glMatrixMode(GL_MODELVIEW);
		glPopMatrix();
		
		glPopAttrib();
		}
	}

void Sandbox::resetNavigation(void)
	{
	/* Construct a navigation transformation to center the sandbox area in the display, facing the viewer, with the long sandbox axis facing to the right: */
	Vrui::NavTransform nav=Vrui::NavTransform::translateFromOriginTo(Vrui::getDisplayCenter());
	nav*=Vrui::NavTransform::scale(Vrui::getDisplaySize()/boxSize);
	Vrui::Vector y=Vrui::getUpDirection();
	Vrui::Vector z=Vrui::getForwardDirection();
	Vrui::Vector x=z^y;
	nav*=Vrui::NavTransform::rotate(Vrui::Rotation::fromBaseVectors(x,y));
	nav*=boxTransform;
	Vrui::setNavigationTransformation(nav);
	}

void Sandbox::eventCallback(Vrui::Application::EventID eventId,Vrui::InputDevice::ButtonCallbackData* cbData)
	{
	if(cbData->newButtonState)
		{
		switch(eventId)
			{
			case 0:
				/* Invert the current pause setting: */
				pauseUpdates=!pauseUpdates;
				
				/* Update the main menu toggle: */
				pauseUpdatesToggle->setToggle(pauseUpdates);
				
				break;
			
			case 1:
				/* Update roughness: */
				if(propertyGridCreator!=0)
					propertyGridCreator->requestRoughnessGrid(GLfloat(waterRoughnessSlider->getValue()));
				
				break;
			
			case 2:
				/* Update absorption rate: */
				if(propertyGridCreator!=0)
					propertyGridCreator->requestAbsorptionGrid(GLfloat(waterAbsorptionSlider->getValue()));

				break;

			case 3:
				/* Previous world (run the curated world-rotation script in the background; also resets the auto-cycle clock): */
				runPreviousWorldCommand();
				break;

			case 4:
				/* Next world (also resets the auto-cycle clock): */
				runNextWorldCommand();
				break;

			case 5:
				/* Color cycle slower; below the floor, turn cycling off: */
				kbCycleSpeed/=1.5f;
				if(kbCycleSpeed<2.0f)
					{
					kbCycleSpeed=10.0f;
					kbCycleOn=false;
					}
				for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
					if(rsIt->elevationColorMap!=0)
						rsIt->elevationColorMap->setColorCycling(kbCycleOn,kbCycleSpeed);
				break;

			case 6:
				/* Color cycle faster; first press turns cycling on at base speed: */
				if(!kbCycleOn)
					{
					kbCycleOn=true;
					kbCycleSpeed=10.0f;
					}
				else
					{
					kbCycleSpeed*=1.5f;
					if(kbCycleSpeed>60.0f)
						kbCycleSpeed=60.0f;
					}
				for(std::vector<RenderSettings>::iterator rsIt=renderSettings.begin();rsIt!=renderSettings.end();++rsIt)
					if(rsIt->elevationColorMap!=0)
						rsIt->elevationColorMap->setColorCycling(kbCycleOn,kbCycleSpeed);
				break;

			case 7:
				/* Wave burst (sonar ping) at the sandbox center: */
				if(fistBumpEnabled&&shockwaveManager!=0&&waterTable!=0)
					{
					double now=Vrui::getApplicationTime();
					const WaterTable2::Box& dom=waterTable->getDomain();
					FistBump::BumpEvent e;
					e.position=FistBump::Vec2(0.5*(dom.min[0]+dom.max[0]),0.5*(dom.min[1]+dom.max[1]));
					e.strength=1.0;
					e.time=now;
					shockwaveManager->spawn(e,now);
					noteShadertoyFistBump(e);
					rdWipeAtWorld(e.position.x,e.position.y); // waveBurst also wipes RD
					}
				break;

			case 8:
				/* Spawn a whale: */
				if(abyssGame!=0)
					abyssGame->spawnWhale();
				break;

			case 9:
				/* Spawn a kraken: */
				if(abyssGame!=0)
					abyssGame->spawnKraken();
				break;

			case 10:
				/* Reset the abyss game: */
				if(abyssGame!=0)
					abyssGame->reset();
				break;

			case 11:
				/* Seed the reaction-diffusion pattern at a random spot (with a
				   margin off the grid borders): */
				if(reactionField!=0)
					reactionField->seedRandom(4.0f);
				break;
			}
		}
	}

void Sandbox::initContext(GLContextData& contextData) const
	{
	/* Create a data item and add it to the context: */
	DataItem* dataItem=new DataItem;
	contextData.addDataItem(this,dataItem);
	}

VRUI_APPLICATION_RUN(Sandbox)
