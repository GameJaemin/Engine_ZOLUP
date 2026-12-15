#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ContentScene.h"
#include <cmath>
#include <cstdint>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <set>
#include <algorithm>

bool CarriedOnHead(const ContentItem& item)
{
	return item.behavior == ContentBehavior::Lure || item.role == "battery" || item.role == "connector";
}

bool IsContentKey(const ContentItem& item)
{
	const std::string& source = item.templateSource.empty() ? item.source : item.templateSource;
	return source == "Storage brass key#0" || source == "Silver key#0";
}
bool IsContentDoor(const ContentItem& item)
{
	return (item.templateSource.empty() ? item.source : item.templateSource) == "Locked exit gate#0";
}
bool IsContentExit(const ContentItem& item)
{
	return item.kind == ContentKind::Exit || (item.templateSource.empty() ? item.source : item.templateSource) == "Elevator floor#0";
}
namespace
{
	bool Finite(float value)
	{
		return std::isfinite(value) && std::abs(value) <= 1000000.0f;
	}
	bool Finite(const Vector3& v)
	{
		return Finite(v.x) && Finite(v.y) && Finite(v.z);
	}
	bool Relative(const std::string& asset)
	{
		if (asset.empty())
		{
			return true;
		}
		const auto path = std::filesystem::path(std::u8string(asset.begin(), asset.end()));
		if (path.has_root_path() || asset.find('\0') != std::string::npos)
		{
			return false;
		}
		for (const auto& part : path)
		{
			if (part == "..")
			{
				return false;
			}
		}
		return true;
	}
} // namespace
std::optional<ContentSoundEvent> GetContentSoundEvent(ContentBehavior behavior)
{
	switch (behavior)
	{
	case ContentBehavior::GlassTile: return ContentSoundEvent{"glass", "Step"};
	case ContentBehavior::BreakablePot: return ContentSoundEvent{"breakable_pot", "Break"};
	case ContentBehavior::CymbalToy: return ContentSoundEvent{"cymbal_toy", "Bump"};
	case ContentBehavior::Lure: return ContentSoundEvent{"lure", "Loop"};
	default: return std::nullopt;
	}
}

bool ValidateContentDocument(const ContentDocument& doc, std::string& error)
{
	if (doc.items.size() > 4096)
	{
		error = "Too many scene items (maximum 4096).";
		return false;
	}
	std::set<std::string> ids, sources;
	int exits = 0;
	int players = 0, monsters = 0;
	std::string playerNames, monsterNames;
	for (const auto& i : doc.items)
	{
		const auto& h = i.interactionBoxHalf;
		if (!Finite(i.interactionBoxCenter) || !Finite(h) ||
			!((h.x == 0 && h.y == 0 && h.z == 0) || (h.x > 0 && h.y > 0 && h.z > 0)))
		{ error = "상호작용 박스는 모든 반크기가 양수이거나 모두 0이어야 합니다: " + i.name; return false; }
		if(i.reusableDevice && (i.puzzleCount<1||i.puzzleCount>16||i.puzzleMistakes<1||i.puzzleMistakes>9||
			!Finite(i.puzzleMarkerSpeed)||i.puzzleMarkerSpeed<=0||!Finite(i.puzzleTrackRadius)||i.puzzleTrackRadius<=0||i.puzzleTrackRadius>1||
			!Finite(i.puzzleTrackGain)||i.puzzleTrackGain<=0||!Finite(i.puzzleTrackLoss)||i.puzzleTrackLoss<0||
			!Finite(i.puzzleWindow)||i.puzzleWindow<=0||!Finite(i.puzzleWindowBonus)||i.puzzleWindowBonus<0||i.puzzleWindow+i.puzzleWindowBonus>1||
			!Finite(i.puzzleBallX)||i.puzzleBallX<=0||!Finite(i.puzzleBallY)||i.puzzleBallY<=0||!Finite(i.alarmSeconds)||i.alarmSeconds<0)) {
			error="Invalid reusable puzzle values: "+i.name;return false;
		}
		if ((i.kind == ContentKind::Existing || !i.source.empty() || !i.templateSource.empty()))
		{
			error = "Independent maps cannot reference a Gallery placement: " + i.name;
			return false;
		}
		if (i.kind == ContentKind::Exit && i.enabled && ++exits > 1)
		{
			error = "An independent map supports one active chapter exit.";
			return false;
		}
		const auto& t = i.transform;
		const auto& vt = i.visualTransform;
		const auto& vq = vt.rotation;
		const auto& sound = i.sound;
		if(!Finite(i.passageFixedPosition)||!Finite(i.passageFixedTarget)||!Finite(i.passageFixedFov)||i.passageFixedFov<10||i.passageFixedFov>120||(i.passageFixedCamera&&(i.passageFixedTarget-i.passageFixedPosition).Length()<.001f)){error="통로 고정 카메라의 위치·시점·화각을 확인하세요: "+i.name;return false;}
		if (((sound.hearingRadius || !sound.wav.empty() || sound.volume != 1.0f) && !GetContentSoundEvent(i.behavior)) ||
			(sound.hearingRadius && !(Finite(*sound.hearingRadius) && *sound.hearingRadius >= 0 && *sound.hearingRadius <= 100000)) ||
			!(Finite(sound.volume) && sound.volume >= 0 && sound.volume <= 1) ||
			(!sound.wav.empty() && (!Relative(sound.wav) || sound.wav.size() > 2048 ||
				!sound.wav.starts_with("Game/Content/") || !sound.wav.ends_with(".wav"))))
		{
			error = "Invalid sound gimmick settings: " + i.name;
			return false;
		}
		for (const auto* wav : {&i.doorOpenWav, &i.doorCloseWav})
		{
			if (wav->empty()) { continue; }
			if ((!IsContentDoor(i) && i.behavior!=ContentBehavior::Door) || wav->size() > 2048 || !Relative(*wav) ||
				!wav->starts_with("Game/Content/") || !wav->ends_with(".wav"))
			{
				error = "Door audio must be a WAV under Game/Content: " + i.name;
				return false;
			}
		}
		if (static_cast<int>(i.behavior) < 0 || i.behavior > ContentBehavior::Mechanism || !Relative(i.visualAsset) || !Finite(vt.position) || !Finite(vt.scale) || vt.scale.x < 0.001f || vt.scale.y < 0.001f || vt.scale.z < 0.001f || !Finite(vq.x) || !Finite(vq.y) || !Finite(vq.z) || !Finite(vq.w) || std::abs(vq.x * vq.x + vq.y * vq.y + vq.z * vq.z + vq.w * vq.w - 1) > 0.001f || !Finite(i.collisionOffset) || !Finite(i.entryPoint) || !Finite(i.hidePoint) || !Finite(i.exitPoint) || !Finite(i.openOffset) || !Finite(i.interactionRadius) || i.interactionRadius <= 0 || !Finite(i.openSeconds) || i.openSeconds < 0.05f || !Finite(i.openYaw) || std::abs(i.openYaw) > 360 || !Finite(i.leafOpenYaw) || std::abs(i.leafOpenYaw) > 180 || i.keyID < 1 || i.keyID > 65535 || i.requiredKeyID < 0 || i.requiredKeyID > 65535 || i.hidingUses < 0 || i.hidingUses > 1000 || i.passageKind < 0 || i.passageKind > 2)
		{
			error = "Invalid gameplay/visual settings: " + i.name;
			return false;
		}
		if(i.hidingExitMask<0||i.hidingExitMask>15){error="Invalid hiding exit mask: "+i.name;return false;}
		if(i.hidingEntryMask<0||i.hidingEntryMask>15){error="Invalid hiding entry mask: "+i.name;return false;}
		if(!(i.hidingCameraHeight>=0&&i.hidingCameraHeight<=1000&&i.hidingAimHeight>=0&&i.hidingAimHeight<=1000&&i.hidingCameraDistance>=10&&i.hidingCameraDistance<=2000&&i.hidingCameraFov>=10&&i.hidingCameraFov<=120)){error="Invalid hiding camera: "+i.name;return false;}
		const float q = t.rotation.x * t.rotation.x + t.rotation.y * t.rotation.y + t.rotation.z * t.rotation.z + t.rotation.w * t.rotation.w;
		if (i.id.empty() || i.id.size() > 256 || !ids.insert(i.id).second || i.name.size() > 512 || i.asset.size() > 2048 || static_cast<int>(i.kind) < 0 || static_cast<int>(i.kind) > static_cast<int>(ContentKind::Exit) || !Finite(t.position) || !Finite(t.scale) || t.scale.x < 0.001f || t.scale.y < 0.001f || t.scale.z < 0.001f || !std::isfinite(q) || std::abs(q - 1.0f) > 0.001f || !Finite(i.groundRise) || !Finite(i.color) || i.color.x < 0 || i.color.y < 0 || i.color.z < 0 || !Finite(i.halfExtents) || i.halfExtents.x <= 0 || i.halfExtents.y <= 0 || i.halfExtents.z <= 0 || !Finite(i.respawnOffset) || (!i.doorType.empty() && i.doorType != "normal" && i.doorType != "reinforced" && i.doorType != "keycard") || !std::isfinite(i.spawnFacing) || i.spawnFacing < -1.0f || i.spawnFacing > 360.0f || !Finite(i.intensity) || i.intensity < 0 || i.intensity > 20 || !Finite(i.range) || i.range <= 0 || !Finite(i.cone) || i.cone <= 0 || i.cone > 90 || !Finite(i.volume) || i.volume < 0 || i.volume > 1 || !Finite(i.minDistance) || i.minDistance <= 0 || !Finite(i.maxDistance) || i.maxDistance <= i.minDistance || !Finite(i.darkRadius) || i.darkRadius < 50 || i.darkRadius > 5000 || !Finite(i.flickerTime) || i.flickerTime < 0.05f || i.flickerTime > 5 || i.order < 0 || i.order > 4095 || !Relative(i.asset) || i.templateSource.size() > 512 || (!i.templateSource.empty() && !i.source.empty()) || (!i.source.empty() && !sources.insert(i.source).second))
		{
			error = "Invalid or duplicate scene item: " + i.name;
			return false;
		}
		if (i.enabled && i.kind == ContentKind::PlayerStart)
		{
			++players;
			playerNames += (playerNames.empty() ? "" : ", ") + i.name;
		}
		if (i.enabled && i.kind == ContentKind::MonsterStart)
		{
			++monsters;
			monsterNames += (monsterNames.empty() ? "" : ", ") + i.name;
		}
	}
	if (players > 1)
	{
		error = "Only one Player Start may be enabled; enabled now: " + playerNames + ". Disable or delete the others.";
		return false;
	}
	if (monsters > 2)
	{
		error = "Too many enabled Monster Starts: " + monsterNames + ". Disable or delete the extra ones.";
		return false;
	}
	error.clear();
	return true;
}
std::string EncodeContentDocument(const ContentDocument& doc)
{
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> w(buffer);
	w.StartObject();
	w.Key("version");
	w.Int(1);
	w.Key("baseLayout");
	// 지문 문자열을 유지해야 이전 체크포인트 파일 이름과 LAN 지문이 그대로 맞는다.
	w.String("babydoll-independent-1");
	w.Key("items");
	w.StartArray();
	for (const auto& i : doc.items)
	{
		w.StartObject();
		const auto str = [&](const char* key, const std::string& v)
		{w.Key(key);w.String(v.data(),static_cast<rapidjson::SizeType>(v.size())); };
		const auto vec = [&](const char* key, const Vector3& v)
		{w.Key(key);w.StartArray();w.Double(v.x);w.Double(v.y);w.Double(v.z);w.EndArray(); };
		const auto number = [&](const char* key, float v)
		{w.Key(key);w.Double(v); };
		const auto boolean = [&](const char* key, bool v)
		{w.Key(key);w.Bool(v); };
		str("id", i.id);
		str("designID", i.designID); str("role", i.role);
		str("triggerEvent", i.triggerEvent); str("triggerTarget", i.triggerTarget);
		str("triggerCondition", i.triggerCondition); str("triggerActions", i.triggerActions);
		boolean("triggerOnce", i.triggerOnce);
		number("mechanismSeconds", i.mechanismSeconds); number("mechanismRadius", i.mechanismRadius);
		if (i.behavior == ContentBehavior::Lure)
		{
			number("lureSoundStart", i.lureSoundStart); number("lureSoundEnd", i.lureSoundEnd);
			number("lureTravelDistance", i.lureTravelDistance); number("lureNoiseRadius", i.lureNoiseRadius);
			number("lureMoveSpeed", i.lureMoveSpeed); number("lureWallStopAngle", i.lureWallStopAngle);
			number("lureSoundInterval", i.lureSoundInterval);
		}
		str("name", i.name);
		str("source", i.source);
		if (!i.templateSource.empty())
		{
			str("templateSource", i.templateSource);
		}
		str("asset", i.asset);
		if (!i.doorOpenWav.empty()) { str("doorOpenWav", i.doorOpenWav); }
		if (!i.doorCloseWav.empty()) { str("doorCloseWav", i.doorCloseWav); }
		if (i.sound.hearingRadius) { w.Key("soundHearingRadius"); w.Double(*i.sound.hearingRadius); }
		if (!i.sound.wav.empty()) { str("soundWav", i.sound.wav); }
		if (i.sound.volume != 1.0f) { w.Key("soundVolume"); w.Double(i.sound.volume); }
		if (!i.visualAsset.empty() || i.visualTransform.position.Length() > 0.00001f || (i.visualTransform.scale - Vector3{1, 1, 1}).Length() > 0.00001f || std::abs(i.visualTransform.rotation.x) + std::abs(i.visualTransform.rotation.y) + std::abs(i.visualTransform.rotation.z) > 0.00001f)
		{
			str("visualAsset", i.visualAsset);
			vec("visualPosition", i.visualTransform.position);
			vec("visualScale", i.visualTransform.scale);
			w.Key("visualRotation");
			w.StartArray();
			for (float v : {i.visualTransform.rotation.x, i.visualTransform.rotation.y, i.visualTransform.rotation.z, i.visualTransform.rotation.w})
			{
				w.Double(v);
			}
			w.EndArray();
		}
		if (i.behavior != ContentBehavior::None)
		{
			if(!i.ownerRoom.empty())str("ownerRoom",i.ownerRoom);
			if(!i.unlockCondition.empty())str("unlockCondition",i.unlockCondition);
			if(!i.openedBy.empty())str("openedBy",i.openedBy);
			if(!i.monitoredShutter.empty())str("monitoredShutter",i.monitoredShutter);
			if(i.shutterBreakSeconds>0)number("shutterBreakSeconds",i.shutterBreakSeconds);
			if(i.generatorShutterBreakSeconds>0)number("generatorShutterBreakSeconds",i.generatorShutterBreakSeconds);
			if(i.reusableDevice) {
				boolean("reusableDevice",true);str("activationCondition",i.activationCondition);str("completionFlag",i.completionFlag);str("successSignal",i.successSignal);str("failureSignal",i.failureSignal);
				number("puzzleCount",float(i.puzzleCount));number("puzzleMistakes",float(i.puzzleMistakes));number("puzzleMarkerSpeed",i.puzzleMarkerSpeed);number("puzzleTrackRadius",i.puzzleTrackRadius);number("puzzleTrackGain",i.puzzleTrackGain);number("puzzleTrackLoss",i.puzzleTrackLoss);number("puzzleWindow",i.puzzleWindow);number("puzzleWindowBonus",i.puzzleWindowBonus);number("puzzleBallX",i.puzzleBallX);number("puzzleBallY",i.puzzleBallY);number("alarmSeconds",i.alarmSeconds);
			}
			w.Key("behavior");
			w.Int(static_cast<int>(i.behavior));
			vec("collisionOffset", i.collisionOffset);
			vec("interactionBoxCenter", i.interactionBoxCenter);
			vec("interactionBoxHalf", i.interactionBoxHalf);
			vec("entryPoint", i.entryPoint);
			vec("hidePoint", i.hidePoint);
			vec("exitPoint", i.exitPoint);
			vec("openOffset", i.openOffset);
			number("interactionRadius", i.interactionRadius);
			number("openSeconds", i.openSeconds);
			number("openYaw", i.openYaw);
			number("leafOpenYaw", i.leafOpenYaw);
			w.Key("keyID");
			w.Int(i.keyID);
			w.Key("requiredKeyID");
			w.Int(i.requiredKeyID);
			w.Key("hidingUses");
			w.Int(i.hidingUses);
			w.Key("hidingExitMask"); w.Int(i.hidingExitMask);
			w.Key("hidingEntrySideOnly"); w.Bool(i.hidingEntrySideOnly);
			w.Key("hidingEntryMask"); w.Int(i.hidingEntryMask);
			w.Key("hidingCamera"); w.StartArray(); for (float v : {i.hidingCameraHeight, i.hidingAimHeight, i.hidingCameraDistance, i.hidingCameraFov}) w.Double(v); w.EndArray();
			w.Key("passageKind");
			w.Int(i.passageKind);
			boolean("passageFixedCamera",i.passageFixedCamera);vec("passageFixedPosition",i.passageFixedPosition);vec("passageFixedTarget",i.passageFixedTarget);number("passageFixedFov",i.passageFixedFov);
			boolean("initiallyLocked", i.initiallyLocked);
			boolean("breakable", i.breakable);
		}
		w.Key("kind");
		w.Int(static_cast<int>(i.kind));
		vec("position", i.transform.position);
		vec("scale", i.transform.scale);
		w.Key("rotation");
		w.StartArray();
		for (float v : {i.transform.rotation.x, i.transform.rotation.y, i.transform.rotation.z, i.transform.rotation.w})
		{
			w.Double(v);
		}
		w.EndArray();
		vec("color", i.color);
		vec("halfExtents", i.halfExtents);
		vec("respawnOffset", i.respawnOffset);
		number("groundRise", i.groundRise);
		number("intensity", i.intensity);
		number("range", i.range);
		number("cone", i.cone);
		number("volume", i.volume);
		number("minDistance", i.minDistance);
		number("maxDistance", i.maxDistance);
		number("darkRadius", i.darkRadius);
		number("flickerTime", i.flickerTime);
		w.Key("order");
		w.Int(i.order);
		boolean("enabled", i.enabled);
		boolean("collision", i.collision);
		boolean("looping", i.looping);
		boolean("proximity", i.proximity);
		if (i.soundPassThrough) { boolean("soundPassThrough", true); }
		if (i.monsterBlocked) { boolean("monsterBlocked", true); }
		if (i.monsterCannotOpen) { boolean("monsterCannotOpen", true); }
		if (!i.doorType.empty()) { str("doorType", i.doorType); }
		if (i.breakKnockCount > 0) { w.Key("breakKnockCount"); w.Int(i.breakKnockCount); }
		if (i.knockInterval > 0.0f) { number("knockInterval", i.knockInterval); }
		if (!i.boardOnEnter) { boolean("boardOnEnter", false); }
		if (i.consumeOnUse) { boolean("consumeOnUse", true); }
		if (i.spawnFacing >= 0.0f) { number("spawnFacing", i.spawnFacing); }
		if (!i.inventoryIcon.empty()) { str("inventoryIcon", i.inventoryIcon); }
		w.EndObject();
	}
	w.EndArray();
	w.EndObject();
	return {buffer.GetString(), buffer.GetSize()};
}
std::string ContentFingerprint(const ContentDocument& doc)
{
	std::uint64_t hash = 14695981039346656037ull;
	for (unsigned char c : EncodeContentDocument(doc))
	{
		hash ^= c;
		hash *= 1099511628211ull;
	}
	return std::to_string(hash);
}
