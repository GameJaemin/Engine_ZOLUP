#include "AudioAuthoringTests.h"

#include "BabyDollAudio.h"
#include "BabyDollApplication.h"
#include "ObjectSoundAuthoring.h"
#include "ProximityLightComponent.h"
#include "AssetManager.h"
#include "Audio/AudioSystem.h"
#include "Component/EngineComponentTypes.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Scene/SnapshotJson.h"
#include "Physics/CollisionProfile.h"
#include "Physics/JoltRuntime.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <limits>

struct AudioAuthoringTests
{
	static void Run(const std::function<void(bool, const char*)>& check)
	{
		AssetManager assets;
		JoltRuntime physics;
		const bool physicsReady = physics.Initialize();
		check(physicsReady, "audio authoring World fixture initializes physics");
		if (!physicsReady) { return; }
		TypeRegistry<Component> registry;
		CollisionProfile collisionProfile;
		check(RegisterEngineComponentTypes(registry) && RegisterPrototypeLightType(), "lamp Inspector type is registered");
		ProximityLightComponent defaults;
		check(defaults.GetNoiseWav().empty() && defaults.GetNoiseVolume() == .22f && defaults.GetNoiseMinDistance() == 200 && defaults.GetNoiseMaxDistance() == 1400,
			"old maps retain the shared lamp WAV, volume and distances");
		const auto* type = TypeRegistry<Component>::Get().Find(defaults);
		World source;
		auto* object = source.CreateGameObject("Authored lamp", {});
		auto component = std::make_unique<ProximityLightComponent>();
		auto* lamp = component.get();
		object->AddComponent(std::move(component));
		const std::string wav = "Game/Content/BabyDoll/Audio/Prototype/RadioStatic.wav";
		const auto set = [&](const char* name, const FieldValue& value) {
			const auto* field = type ? TypeRegistry<Component>::FindField(*type, name) : nullptr;
			return field && field->set(*lamp, value);
		};
		check(set("noiseWav", wav) && set("noiseVolume", .11f) && set("noiseMaxDistanceCm", 600.f) && set("noiseMinDistanceCm", 50.f),
			"Inspector edits lamp WAV, volume and both distances");
		check(!set("noiseVolume", -1.f) && !set("noiseMinDistanceCm", 0.f) && !set("noiseMaxDistanceCm", std::numeric_limits<float>::quiet_NaN()),
			"lamp Inspector rejects invalid sound values");
		const auto snapshot = CaptureWorld(source);
		rapidjson::Document document;
		document.SetObject();
		rapidjson::Value objects;
		const bool written = snapshot && WriteGameObjects(snapshot->objects, assets, document.GetAllocator(), objects, "audio authoring test");
		const auto read = written ? ReadGameObjects(objects, assets, "audio authoring test") : std::nullopt;
		World restored;
		SceneSnapshot loaded;
		if (read) { loaded.objects = *read; }
		const bool restoredOK = read && RestoreWorld(loaded, restored);
		const auto* copy = restoredOK ? restored.FindGameObject(object->GetObjectID())->GetComponent<ProximityLightComponent>() : nullptr;
		check(copy && copy->GetNoiseWav() == wav && copy->GetNoiseVolume() == .11f && copy->GetNoiseMinDistance() == 50 && copy->GetNoiseMaxDistance() == 600,
			"lamp WAV, volume and distances survive map JSON and Play snapshot round trip");
		const Vector3 fixture{0, 105, 0};
		check(CalculateLampNoiseGain(2, 2, fixture, {}, true, .11f, 50, 600) == .11f &&
			CalculateLampNoiseGain(2, 2, fixture, {600, 0, 0}, true, .11f, 50, 600) == 0 &&
			CalculateLampNoiseGain(2, 2, fixture, {}, true, 0, 50, 600) == 0,
			"authored lamp volume, maximum hearing distance and mute affect output gain");

		AudioSystem system;
		system.SetMasterVolume(0); // Exercise real playback without audible test noise.
		const bool device = system.Initialize();
		check(device, "audio authoring regression opens a muted output device");
		if (!device) { return; }
		BabyDollAudio audio;
		check(audio.Initialize(system), "audio authoring loads game cues");
		const auto active = [&](const char* sourceID) -> const BabyDollSoundVoice* {
			const auto found = std::find_if(audio.playing.begin(), audio.playing.end(), [&](const auto& voice) { return voice.loopSource == sourceID && !voice.retiring; });
			return found == audio.playing.end() ? nullptr : &*found;
		};
		const std::string radioOverride = "Game/Content/BabyDoll/Audio/LampNoise.wav";
		audio.UpdateLoop("radio_static", {}, true, .5f, radioOverride, "radio.a");
		const auto* a = active("radio.a");
		check(a && a->wav == radioOverride && std::abs(a->baseVolume - .225f) < .0001f && system.IsSoundPlaying(a->id),
			"radio Loop starts its WAV override with the authored volume multiplier");
		const auto firstID = a ? a->id : SoundID{};
		audio.UpdateLoop("radio_static", {100, 0, 0}, true, .25f, radioOverride, "radio.a");
		a = active("radio.a");
		check(a && a->id == firstID && std::abs(a->baseVolume - .1125f) < .0001f,
			"editing Loop volume updates existing playback without restarting");
		audio.UpdateLoop("radio_static", {}, true, 1, {}, "radio.b");
		check(active("radio.a") && active("radio.b") && active("radio.a")->id != active("radio.b")->id && active("radio.b")->wav.empty(),
			"two sound rows sharing one cue keep independent WAV and volume settings");
		audio.UpdateLoop("radio_static", {}, true, .25f, wav, "radio.a");
		check(active("radio.a") && active("radio.a")->id != firstID && active("radio.b"), "changing Loop WAV replaces only that row's playback");
		audio.UpdateLoop("radio_static", {}, true, 0, {}, "radio.a");
		check(!active("radio.a") && active("radio.b"), "zero Loop volume mutes only the edited row");
		audio.UpdateLoop("radio_static", {}, false, 1, {}, "radio.b");
		check(!active("radio.b"), "Loop condition off retires its playback");
		audio.UpdateLoop("radio_static", {}, true, 1, "Game/Content/BabyDoll/Audio/missing.wav", "radio.invalid");
		check(!active("radio.invalid"), "invalid Loop override is rejected instead of playing the default WAV");
		audio.UpdateLoop("radio_static", {}, true, 1, "Game/Content/BabyDoll/Audio/Horror/exhibition_air.wav", "radio.stereo");
		check(!active("radio.stereo"), "spatial Loop rejects a stereo WAV override");

		check(audio.UpdateLampNoise(0, fixture, .11f, wav, 50, 600) && audio.lampVoices[0].clip == assets.LoadAudioClip(wav) && audio.lampVoices[0].gain == .11f,
			"lamp playback uses its own WAV and volume");
		const auto lampID = audio.lampVoices[0].id;
		check(audio.UpdateLampNoise(0, fixture, .05f, wav, 50, 600) && audio.lampVoices[0].id == lampID,
			"lamp volume updates without restarting the loop");
		check(audio.UpdateLampNoise(0, fixture, .05f, wav, 50, 900) && audio.lampVoices[0].id != lampID && audio.lampVoices[0].maxDistanceCm == 900,
			"lamp distance edits rebuild playback attenuation");
		check(audio.UpdateLampNoise(1, fixture, .22f) && audio.lampVoices[1].clip == audio.lampNoise,
			"empty lamp WAV retains default sound independently of edited lamps");
		check(!audio.UpdateLampNoise(0, fixture, .1f, "Game/Content/BabyDoll/Audio/missing.wav", 50, 900) && !audio.lampVoices[0].id,
			"invalid lamp WAV stops the previous sound without falling back");
		check(!audio.UpdateLampNoise(0, fixture, .1f, "Game/Content/BabyDoll/Audio/Horror/exhibition_air.wav", 50, 900) && !audio.lampVoices[0].id,
			"lamp rejects a stereo WAV override");
		audio.StopAll();
		check(audio.playing.empty() && std::all_of(audio.lampVoices.begin(), audio.lampVoices.end(), [](const auto& voice) { return !voice.id; }),
			"Stop clears authored radio and lamp playback");
		audio.Shutdown();
		system.Shutdown();
	}

	static void PlacedLoops(BabyDollApplication& app, const std::function<void(bool, const char*)>& check)
	{
		ObjectSoundEventComponent* row = nullptr;
		for (const auto& loop : app.soundLoops)
		{
			auto* object = app.world->FindGameObject(loop.row);
			auto* candidate = object ? object->GetComponent<ObjectSoundEventComponent>() : nullptr;
			if (candidate && candidate->sfxID == "radio_static") { row = candidate; break; }
		}
		check(row != nullptr, "placed radio has an editable Loop sound row");
		if (!row) { return; }
		const auto savedWav = row->wav;
		const auto savedCondition = row->condition;
		const auto savedVolume = row->volume;
		const auto savedEnabled = row->enabled;
		row->wav = "Game/Content/BabyDoll/Audio/LampNoise.wav";
		row->condition.clear();
		row->volume = .5f;
		row->enabled = true;
		app.audio.StopAll();
		app.UpdateAuthoredSoundLoops(true);
		const auto source = row->GetGameObject()->GetObjectID().ToString();
		const auto voice = std::find_if(app.audio.playing.begin(), app.audio.playing.end(), [&](const auto& v) { return v.loopSource == source && !v.retiring; });
		check(voice != app.audio.playing.end() && voice->wav == row->wav && std::abs(voice->baseVolume - .225f) < .0001f,
			"placed radio runtime forwards Inspector WAV and volume to real playback");
		row->volume = 0;
		app.UpdateAuthoredSoundLoops(true);
		check(std::none_of(app.audio.playing.begin(), app.audio.playing.end(), [&](const auto& v) { return v.loopSource == source && !v.retiring; }),
			"placed radio runtime honors zero Inspector volume");
		row->wav = savedWav;
		row->condition = savedCondition;
		row->volume = savedVolume;
		row->enabled = savedEnabled;
		app.audio.StopAll();
	}
};

void RunAudioAuthoringTests(const std::function<void(bool, const char*)>& check)
{
	AudioAuthoringTests::Run(check);
}

void RunPlacedLoopAudioTests(BabyDollApplication& app, const std::function<void(bool, const char*)>& check)
{
	AudioAuthoringTests::PlacedLoops(app, check);
}
