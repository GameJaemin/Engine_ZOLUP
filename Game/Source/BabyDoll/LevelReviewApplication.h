#pragma once

#include "Engine.h"
#include "IApplication.h"
#include "WorldContext.h"
#include "World.h"
#include "Viewport.h"
#include "Paths.h"
#include "Scene/LevelLoader.h"
#include "Component/StaticMeshComponent.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "Mesh/StaticMesh.h"
#include "LevelCharacterComponents.h"
#include "Core/Log.h"

#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

// Content-only verification runner. Uses public engine APIs; no editor automation or engine patch.
class LevelReviewApplication final : public IApplication
{
public:
	explicit LevelReviewApplication(std::string file) : levelPath(std::move(file)) {}
	bool OnInitialize(Engine& owner) override
	{
		engine=&owner;
		if(TypeRegistry<Component>::Get().FindByName("BabyDollCharacterComponent"))ValidateEmptyAuthoring();
		context=&engine->CreateWorldContext();context->SetRunning(false);
		context->SetWorld(std::make_unique<World>());
		std::filesystem::path source,saved;
		Require(Paths::GetAbsolutePath(levelPath,source),"resolve level");
		Require(LoadLevel(source,*context->GetWorld()).has_value(),"load authored level");
		Validate(*context->GetWorld());
		Require(Paths::GetAbsolutePath("Intermediate/AssetPipeline/LV01_Current_Native.json",saved),"resolve save path");
		Require(SaveLevel(saved,*context->GetWorld()),"native save");
		{ World restored;Require(LoadLevel(saved,restored).has_value(),"reload native save");Validate(restored); }
		Log::Write(LogLevel::Info,"LV01","PASS native load/save/reload with Character and Enemy references");
		Require(target.Initialize(L"LV01.ContentReview",1792,1008),"review target");
		auto viewport=std::make_unique<Viewport>();viewport->SetWorldContext(context);viewport->SetRenderTarget(&target);engine->AddViewport(std::move(viewport));
		return true;
	}
	void OnUpdate(const InputState&,float) override
	{
		++frames;
		if(requested)for(const auto& result:Hakko::DataHub::ReadbackResultList)
		{
			if(result.texId!=target.FindTextureID())continue;
			Require(result.rawData.size()==static_cast<std::size_t>(result.width)*result.height*4,"readback size");
			std::filesystem::path output;Require(Paths::GetAbsolutePath("Intermediate/AssetPipeline/LV01_Current_Preview.ppm",output),"render path");
			std::ofstream stream(output,std::ios::binary);stream<<"P6\n"<<result.width<<' '<<result.height<<"\n255\n";
			for(std::size_t i=0;i<result.rawData.size();i+=4)stream.write(reinterpret_cast<const char*>(result.rawData.data()+i),3);
			stream.close();Require(!stream.fail(),"write render");
			Log::Write(LogLevel::Info,"LV01","PASS rendered prototype characters and complete map");engine->RequestExit();return;
		}
		if(frames==90){Hakko::DataHub::RTB_ReadbackTexture request{};request.texId=target.FindTextureID();Hakko::DataHub::SendRTB(request);requested=true;}
		if(frames>600)throw std::runtime_error("LV01 render readback timed out");
	}
	void OnShutdown() noexcept override
	{
		target.Shutdown();
		if(context){context->SetWorld(nullptr);context=nullptr;}
	}
private:
	static void ValidateEmptyAuthoring()
	{
		World world;
		for(bool enemy:{false,true})
		{
			auto* actor=world.CreateGameObject(std::string(enemy?"Empty enemy":"Empty character"),{});
			auto* component=static_cast<BabyDollCharacterComponent*>(enemy?actor->AddComponent(std::make_unique<BabyDollEnemyComponent>()):actor->AddComponent(std::make_unique<BabyDollCharacterComponent>()));
			Require(component&&component->SetBuildPrototype(true),"empty + component prototype action");
			const auto count=world.GetGameObjects().size();Require(component->SetBuildPrototype(true)&&world.GetGameObjects().size()==count,"no duplicate visual action");
			const float height=enemy?300.0f:120.0f;
			Require(component->SetHeight(height*.8f),"editable component height");
			Vector3 minimum{1e9f,1e9f,1e9f},maximum{-1e9f,-1e9f,-1e9f};Bounds(*actor,minimum,maximum);
			Require(std::abs(maximum.y-minimum.y-height*.8f)<.1f&&std::abs(minimum.y)<.1f,"empty component visual dimensions");
		}
		Log::Write(LogLevel::Info,"LV01","PASS Empty + Character/Enemy prototype visual action and height editing");
	}
	static void Require(bool condition,const char* message){if(!condition)throw std::runtime_error(std::string("LV01 verification failed: ")+message);}
	static void Bounds(const GameObject& object,Vector3& minimum,Vector3& maximum)
	{
		const auto* transform=object.GetComponent<TransformComponent>();
		if(const auto* component=object.GetComponent<StaticMeshComponent>())if(const auto& mesh=component->GetStaticMesh())for(const auto& vertex:mesh->vertices)
		{
			const auto point=transform->GetWorldMatrix().TransformPoint(vertex.position);
			minimum={(std::min)(minimum.x,point.x),(std::min)(minimum.y,point.y),(std::min)(minimum.z,point.z)};
			maximum={(std::max)(maximum.x,point.x),(std::max)(maximum.y,point.y),(std::max)(maximum.z,point.z)};
		}
		for(const auto* child:object.GetChildren())Bounds(*child,minimum,maximum);
	}
	static void Validate(World& world)
	{
		int characters=0,enemies=0;
		for(const auto& object:world.GetGameObjects())if(const auto* character=object->GetComponent<BabyDollCharacterComponent>())
		{
			const auto* visual=character->GetVisualRoot();Require(visual!=nullptr,"visual reference");
			Vector3 minimum{1e9f,1e9f,1e9f},maximum{-1e9f,-1e9f,-1e9f};Bounds(*visual->GetGameObject(),minimum,maximum);
			Require(std::abs(maximum.y-minimum.y-character->GetHeight())<.1f,"visible height");
			Require(std::abs(minimum.y-object->GetComponent<TransformComponent>()->GetWorldPosition().y)<.1f,"feet on floor");
			if(object->GetComponent<BabyDollEnemyComponent>())++enemies;else ++characters;
		}
		if(characters==0&&enemies==0)for(const auto& object:world.GetGameObjects())
		{
			if(object->GetName().find(" / HTML ")==std::string::npos && object->GetName().find(" / 크기 비교 전용")==std::string::npos)continue;
			const bool enemy=object->GetName().starts_with("스티치");
			Vector3 minimum{1e9f,1e9f,1e9f},maximum{-1e9f,-1e9f,-1e9f};Bounds(*object,minimum,maximum);
			Require(std::abs(maximum.y-minimum.y-(enemy?300.0f:120.0f))<.1f,"portable actor height");
			Require(std::abs(minimum.y-object->GetComponent<TransformComponent>()->GetWorldPosition().y)<.1f,"portable actor floor");
			if(enemy)++enemies;else ++characters;
		}
		Require(characters==1&&enemies==1,"one authored player and one authored enemy");
		Require(world.GetActiveCamera()!=nullptr,"saved review camera");
	}
	std::string levelPath;
	Engine* engine=nullptr;
	WorldContext* context=nullptr;
	TextureRenderTarget2D target;
	int frames=0;
	bool requested=false;
};
