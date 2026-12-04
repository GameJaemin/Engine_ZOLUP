#include "JoltObjectLayers.h"

JoltObjectLayerPairFilter::JoltObjectLayerPairFilter()
	: JPH::ObjectLayerPairFilterTable(JoltObjectLayers::Count)
{
	EnableCollision(JoltObjectLayers::Static, JoltObjectLayers::Kinematic);
	EnableCollision(JoltObjectLayers::Static, JoltObjectLayers::Dynamic);
	EnableCollision(JoltObjectLayers::Dynamic, JoltObjectLayers::Kinematic);
	EnableCollision(JoltObjectLayers::Dynamic, JoltObjectLayers::Dynamic);
	EnableCollision(JoltObjectLayers::Sensor, JoltObjectLayers::Kinematic);
	EnableCollision(JoltObjectLayers::Sensor, JoltObjectLayers::Dynamic);
	EnableCollision(JoltObjectLayers::Sensor, JoltObjectLayers::Sensor);
}
