#include "JoltBroadPhaseLayers.h"

#include "JoltObjectLayers.h"

JoltBroadPhaseLayerMapping::JoltBroadPhaseLayerMapping()
	: JPH::BroadPhaseLayerInterfaceTable(JoltObjectLayers::Count, JoltBroadPhaseLayers::Count)
{
	MapObjectToBroadPhaseLayer(JoltObjectLayers::Static, JoltBroadPhaseLayers::Static);
	MapObjectToBroadPhaseLayer(JoltObjectLayers::Kinematic, JoltBroadPhaseLayers::Kinematic);
	MapObjectToBroadPhaseLayer(JoltObjectLayers::Dynamic, JoltBroadPhaseLayers::Dynamic);
	MapObjectToBroadPhaseLayer(JoltObjectLayers::Sensor, JoltBroadPhaseLayers::Sensor);
}
