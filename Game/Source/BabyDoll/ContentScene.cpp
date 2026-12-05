#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ContentScene.h"
#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <set>
#include <algorithm>

const char* ContentKindName(ContentKind kind)
{
	static constexpr const char* names[]{"Existing", "Box", "Model", "Point light", "Spot light", "Player start", "Monster start", "Patrol point", "Checkpoint", "Spatial sound", "Collision volume", "Ground region", "Traversal link", "Chapter exit"};
	return names[static_cast<int>(kind)];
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
void MergeNewContentDefaults(ContentDocument& document, const ContentDocument& defaults)
{
	if (document.independent) { return; }
	for (const ContentItem& item : defaults.items)
	{
		if (item.source.empty())
		{
			continue;
		}
		const bool exists = std::any_of(document.items.begin(), document.items.end(), [&](const ContentItem& entry)
										{ return entry.source == item.source; });
		if (!exists)
		{
			document.items.push_back(item);
		}
	}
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

bool ValidateContentDocument(const ContentDocument& doc, std::string& error, bool floorMonsters)
{
	if (doc.items.size() > 4096)
	{
		error = "Too many scene items (maximum 4096).";
		return false;
	}
	std::set<std::string> ids, sources;
	int exits = 0;
	int players = 0, monsters = 0;
	for (const auto& i : doc.items)
	{
		if (doc.independent && (i.kind == ContentKind::Existing || !i.source.empty() || !i.templateSource.empty()))
		{
			error = "Independent maps cannot reference a Gallery placement: " + i.name;
			return false;
		}
		if (i.kind == ContentKind::Exit && (!doc.independent || (i.enabled && ++exits > 1)))
		{
			error = "An independent map supports one active chapter exit.";
			return false;
		}
		const auto& t = i.transform;
		const auto& vt = i.visualTransform;
		const auto& vq = vt.rotation;
		const auto& sound = i.sound;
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
			if (!IsContentDoor(i) || wav->size() > 2048 || !Relative(*wav) ||
				!wav->starts_with("Game/Content/") || !wav->ends_with(".wav"))
			{
				error = "Door audio must be a WAV under Game/Content: " + i.name;
				return false;
			}
		}
		if (static_cast<int>(i.behavior) < 0 || i.behavior > ContentBehavior::Lure || !Relative(i.visualAsset) || !Finite(vt.position) || !Finite(vt.scale) || vt.scale.x < 0.001f || vt.scale.y < 0.001f || vt.scale.z < 0.001f || !Finite(vq.x) || !Finite(vq.y) || !Finite(vq.z) || !Finite(vq.w) || std::abs(vq.x * vq.x + vq.y * vq.y + vq.z * vq.z + vq.w * vq.w - 1) > 0.001f || !Finite(i.collisionOffset) || !Finite(i.entryPoint) || !Finite(i.hidePoint) || !Finite(i.exitPoint) || !Finite(i.openOffset) || !Finite(i.interactionRadius) || i.interactionRadius <= 0 || !Finite(i.openSeconds) || i.openSeconds < 0.05f || !Finite(i.openYaw) || std::abs(i.openYaw) > 360 || i.keyID < 1 || i.keyID > 65535 || i.requiredKeyID < 0 || i.requiredKeyID > 65535 || i.hidingUses < 0 || i.hidingUses > 1000 || i.passageKind < 0 || i.passageKind > 2)
		{
			error = "Invalid gameplay/visual settings: " + i.name;
			return false;
		}
		const float q = t.rotation.x * t.rotation.x + t.rotation.y * t.rotation.y + t.rotation.z * t.rotation.z + t.rotation.w * t.rotation.w;
		if (i.id.empty() || i.id.size() > 256 || !ids.insert(i.id).second || i.name.size() > 512 || i.asset.size() > 2048 || static_cast<int>(i.kind) < 0 || static_cast<int>(i.kind) > static_cast<int>(ContentKind::Exit) || !Finite(t.position) || !Finite(t.scale) || t.scale.x < 0.001f || t.scale.y < 0.001f || t.scale.z < 0.001f || !std::isfinite(q) || std::abs(q - 1.0f) > 0.001f || !Finite(i.groundRise) || !Finite(i.color) || i.color.x < 0 || i.color.y < 0 || i.color.z < 0 || !Finite(i.halfExtents) || i.halfExtents.x <= 0 || i.halfExtents.y <= 0 || i.halfExtents.z <= 0 || !Finite(i.respawnOffset) || !Finite(i.intensity) || i.intensity < 0 || i.intensity > 20 || !Finite(i.range) || i.range <= 0 || !Finite(i.cone) || i.cone <= 0 || i.cone > 90 || !Finite(i.volume) || i.volume < 0 || i.volume > 1 || !Finite(i.minDistance) || i.minDistance <= 0 || !Finite(i.maxDistance) || i.maxDistance <= i.minDistance || !Finite(i.darkRadius) || i.darkRadius < 50 || i.darkRadius > 5000 || !Finite(i.flickerTime) || i.flickerTime < 0.05f || i.flickerTime > 5 || i.order < 0 || i.order > 4095 || !Relative(i.asset) || i.templateSource.size() > 512 || (!i.templateSource.empty() && !i.source.empty()) || (!i.source.empty() && !sources.insert(i.source).second))
		{
			error = "Invalid or duplicate scene item: " + i.name;
			return false;
		}
		if (i.enabled && i.kind == ContentKind::PlayerStart)
		{
			++players;
		}
		if (i.enabled && i.kind == ContentKind::MonsterStart)
		{
			++monsters;
		}
	}
	if (players > 1 || monsters > (floorMonsters ? 2 : 1))
	{
		error = "The scene allows at most one enabled player start and monster start.";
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
	w.String(doc.independent ? "babydoll-independent-1" : "babydoll-graybox-1");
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
			w.Key("behavior");
			w.Int(static_cast<int>(i.behavior));
			vec("collisionOffset", i.collisionOffset);
			vec("entryPoint", i.entryPoint);
			vec("hidePoint", i.hidePoint);
			vec("exitPoint", i.exitPoint);
			vec("openOffset", i.openOffset);
			number("interactionRadius", i.interactionRadius);
			number("openSeconds", i.openSeconds);
			number("openYaw", i.openYaw);
			w.Key("keyID");
			w.Int(i.keyID);
			w.Key("requiredKeyID");
			w.Int(i.requiredKeyID);
			w.Key("hidingUses");
			w.Int(i.hidingUses);
			w.Key("passageKind");
			w.Int(i.passageKind);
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
		w.EndObject();
	}
	w.EndArray();
	w.EndObject();
	return {buffer.GetString(), buffer.GetSize()};
}
bool DecodeContentDocument(const std::string& json, ContentDocument& output, std::string& error)
{
	rapidjson::Document d;
	d.Parse(json.data(), json.size());
	if (d.HasParseError() || !d.IsObject() || !d.HasMember("version") || !d["version"].IsInt() || d["version"].GetInt() != 1 || !d.HasMember("baseLayout") || !d["baseLayout"].IsString() || (std::string_view(d["baseLayout"].GetString()) != "babydoll-graybox-1" && std::string_view(d["baseLayout"].GetString()) != "babydoll-independent-1") || !d.HasMember("items") || !d["items"].IsArray() || d["items"].Size() > 4096)
	{
		error = "Invalid scene format or incompatible base layout.";
		return false;
	}
	ContentDocument next;
	next.independent = std::string_view(d["baseLayout"].GetString()) == "babydoll-independent-1";
	for (const auto& v : d["items"].GetArray())
	{
		ContentItem i;
		bool ok = v.IsObject();
		const auto str = [&](const char* k, std::string& out)
		{if(!ok||!v.HasMember(k)||!v[k].IsString()){ok=false;return;}out.assign(v[k].GetString(),v[k].GetStringLength()); };
		const auto number = [&](const char* k, float& out)
		{if(!ok||!v.HasMember(k)||!v[k].IsNumber()||!std::isfinite(v[k].GetDouble())||std::abs(v[k].GetDouble())>1000000){ok=false;return;}out=v[k].GetFloat(); };
		const auto boolean = [&](const char* k, bool& out)
		{if(!ok||!v.HasMember(k)||!v[k].IsBool()){ok=false;return;}out=v[k].GetBool(); };
		const auto vec = [&](const char* k, Vector3& out)
		{if(!ok||!v.HasMember(k)||!v[k].IsArray()||v[k].Size()!=3){ok=false;return;}float a[3]{};for(int n=0;n<3;++n){if(!v[k][n].IsNumber()||std::abs(v[k][n].GetDouble())>1000000){ok=false;return;}a[n]=v[k][n].GetFloat();}out={a[0],a[1],a[2]}; };
		str("id", i.id);
		str("name", i.name);
		str("source", i.source);
		if (v.HasMember("templateSource"))
		{
			str("templateSource", i.templateSource);
		}
		str("asset", i.asset);
		if (v.HasMember("doorOpenWav")) { str("doorOpenWav", i.doorOpenWav); }
		if (v.HasMember("doorCloseWav")) { str("doorCloseWav", i.doorCloseWav); }
		if (v.HasMember("soundHearingRadius")) { number("soundHearingRadius", i.sound.hearingRadius.emplace()); }
		if (v.HasMember("soundWav")) { str("soundWav", i.sound.wav); }
		if (v.HasMember("soundVolume")) { number("soundVolume", i.sound.volume); }
		if (v.HasMember("visualAsset"))
		{
			str("visualAsset", i.visualAsset);
			vec("visualPosition", i.visualTransform.position);
			vec("visualScale", i.visualTransform.scale);
			if (!v.HasMember("visualRotation") || !v["visualRotation"].IsArray() || v["visualRotation"].Size() != 4)
			{
				error = "Invalid visual rotation.";
				return false;
			}
			float q[4];
			for (int n = 0; n < 4; ++n)
			{
				if (!v["visualRotation"][n].IsNumber())
				{
					error = "Invalid visual rotation.";
					return false;
				}
				q[n] = v["visualRotation"][n].GetFloat();
			}
			i.visualTransform.rotation = {q[0], q[1], q[2], q[3]};
		}
		if (v.HasMember("behavior"))
		{
			const auto integer = [&](const char* key, int& value)
			{if(!v.HasMember(key)||!v[key].IsInt()){ok=false;return;}value=v[key].GetInt(); };
			int behavior = 0;
			integer("behavior", behavior);
			i.behavior = static_cast<ContentBehavior>(behavior);
			vec("collisionOffset", i.collisionOffset);
			vec("entryPoint", i.entryPoint);
			vec("hidePoint", i.hidePoint);
			vec("exitPoint", i.exitPoint);
			vec("openOffset", i.openOffset);
			number("interactionRadius", i.interactionRadius);
			number("openSeconds", i.openSeconds);
			number("openYaw", i.openYaw);
			integer("keyID", i.keyID);
			integer("requiredKeyID", i.requiredKeyID);
			integer("hidingUses", i.hidingUses);
			integer("passageKind", i.passageKind);
			boolean("initiallyLocked", i.initiallyLocked);
			boolean("breakable", i.breakable);
		}
		if (!ok || !v.HasMember("kind") || !v["kind"].IsInt() || !v.HasMember("order") || !v["order"].IsInt())
		{
			error = "Missing item kind/order.";
			return false;
		}
		i.kind = static_cast<ContentKind>(v["kind"].GetInt());
		i.order = v["order"].GetInt();
		vec("position", i.transform.position);
		vec("scale", i.transform.scale);
		vec("color", i.color);
		vec("halfExtents", i.halfExtents);
		vec("respawnOffset", i.respawnOffset);
		if (!v.HasMember("rotation") || !v["rotation"].IsArray() || v["rotation"].Size() != 4)
		{
			error = "Invalid rotation.";
			return false;
		}
		float q[4]{};
		for (int n = 0; n < 4; ++n)
		{
			if (!v["rotation"][n].IsNumber() || std::abs(v["rotation"][n].GetDouble()) > 1.001)
			{
				error = "Invalid rotation.";
				return false;
			}
			q[n] = v["rotation"][n].GetFloat();
		}
		i.transform.rotation = {q[0], q[1], q[2], q[3]};
		number("groundRise", i.groundRise);
		number("intensity", i.intensity);
		number("range", i.range);
		number("cone", i.cone);
		number("volume", i.volume);
		number("minDistance", i.minDistance);
		number("maxDistance", i.maxDistance);
		number("darkRadius", i.darkRadius);
		number("flickerTime", i.flickerTime);
		boolean("enabled", i.enabled);
		boolean("collision", i.collision);
		boolean("looping", i.looping);
		boolean("proximity", i.proximity);
		if (v.HasMember("soundPassThrough")) { boolean("soundPassThrough", i.soundPassThrough); }
		if (!ok)
		{
			error = "Missing or invalid scene item field.";
			return false;
		}
		next.items.push_back(std::move(i));
	}
	if (!ValidateContentDocument(next, error))
	{
		return false;
	}
	output = std::move(next);
	return true;
}
bool SaveContentDocument(const std::filesystem::path& path, const ContentDocument& doc, std::string& error)
{
	if (!ValidateContentDocument(doc, error))
	{
		return false;
	}
	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	if (ec)
	{
		error = ec.message();
		return false;
	}
	const auto temp = path.wstring() + L".tmp";
	std::ofstream f(temp, std::ios::binary | std::ios::trunc);
	const auto json = EncodeContentDocument(doc);
	f.write(json.data(), json.size());
	f.close();
	if (!f || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		error = "Could not replace scene file; previous save is preserved.";
		return false;
	}
	error.clear();
	return true;
}
bool LoadContentDocument(const std::filesystem::path& path, ContentDocument& doc, std::string& error)
{
	std::error_code ec;
	auto size = std::filesystem::file_size(path, ec);
	if (ec || size > 16 * 1024 * 1024)
	{
		error = "Scene file missing or too large.";
		return false;
	}
	std::ifstream f(path, std::ios::binary);
	std::string json((std::istreambuf_iterator<char>(f)), {});
	if (!f)
	{
		error = "Could not read scene.";
		return false;
	}
	return DecodeContentDocument(json, doc, error);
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
std::optional<ContentItem> MakeContentCopy(const ContentItem& item, const ContentDocument& destination, const Vector3& offset, std::string& error)
{
	if (IsContentKey(item) || IsContentDoor(item) || IsContentExit(item))
	{
		error = "This gameplay placement is unique. Move or delete the existing placement.";
		return std::nullopt;
	}
	if (item.kind == ContentKind::PlayerStart || item.kind == ContentKind::MonsterStart)
	{
		error = "The scene has one player start and one monster start. Move the existing start marker.";
		return std::nullopt;
	}
	if (destination.items.size() >= 4096)
	{
		error = "The scene item limit has been reached.";
		return std::nullopt;
	}
	ContentItem copy = item;
	for (unsigned number = 1;; ++number)
	{
		const std::string id = "new:" + std::to_string(number);
		bool exists = false;
		for (const ContentItem& entry : destination.items)
		{
			if (entry.id == id)
			{
				exists = true;
				break;
			}
		}
		if (!exists)
		{
			copy.id = id;
			break;
		}
	}
	if (!copy.source.empty() && copy.kind != ContentKind::Ground)
	{
		copy.templateSource = copy.source;
	}
	copy.source.clear();
	copy.name += " copy";
	copy.transform.position += offset;
	if (copy.kind == ContentKind::Patrol)
	{
		int last = -1;
		for (const ContentItem& entry : destination.items)
		{
			if (entry.kind == ContentKind::Patrol)
			{
				last = (std::max)(last, entry.order);
			}
		}
		copy.order = (std::min)(4095, last + 1);
	}
	error.clear();
	return copy;
}
void ContentHistory::Commit(const ContentDocument& before, const ContentDocument& after)
{
	if (EncodeContentDocument(before) == EncodeContentDocument(after))
	{
		return;
	}
	undo.push_back(before);
	if (undo.size() > 128)
	{
		undo.erase(undo.begin());
	}
	redo.clear();
}
bool ContentHistory::Undo(ContentDocument& doc)
{
	if (undo.empty())
	{
		return false;
	}
	redo.push_back(doc);
	doc = std::move(undo.back());
	undo.pop_back();
	return true;
}
bool ContentHistory::Redo(ContentDocument& doc)
{
	if (redo.empty())
	{
		return false;
	}
	undo.push_back(doc);
	doc = std::move(redo.back());
	redo.pop_back();
	return true;
}

bool SaveContentPrefab(const std::filesystem::path& path, const ContentItem& item, std::string& error)
{
	ContentItem reusable = item;
	if (!item.source.empty() || !item.templateSource.empty())
	{
		error = "Use a standalone model/box with a gameplay behavior for a reusable content prefab.";
		return false;
	}
	if (item.kind != ContentKind::Model && item.kind != ContentKind::Box)
	{
		error = "Content prefabs support model and box placements.";
		return false;
	}
	reusable.id = "prefab";
	reusable.transform.position = {};
	reusable.enabled = true;
	return SaveContentDocument(path, ContentDocument{{reusable}}, error);
}
bool LoadContentPrefab(const std::filesystem::path& path, ContentItem& item, std::string& error)
{
	ContentDocument doc;
	if (!LoadContentDocument(path, doc, error))
	{
		return false;
	}
	if (doc.items.size() != 1 || !doc.items[0].source.empty() || !doc.items[0].templateSource.empty() || (doc.items[0].kind != ContentKind::Model && doc.items[0].kind != ContentKind::Box))
	{
		error = "Invalid standalone content prefab.";
		return false;
	}
	item = doc.items[0];
	return true;
}
