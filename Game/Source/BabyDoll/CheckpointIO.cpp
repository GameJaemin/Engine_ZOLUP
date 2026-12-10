#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "CheckpointIO.h"
#include "BabyDollApplication.h"
#include <rapidjson/document.h>
#include <rapidjson/writer.h>
#include <rapidjson/stringbuffer.h>
#include <Windows.h>
#include <fstream>
#include <iterator>
#include <set>

std::string EncodePrototypeCheckpoint(const PrototypeCheckpoint& state)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	const auto array = [&](const char* key, std::initializer_list<double> values)
	{
		writer.Key(key); writer.StartArray(); for (double value : values) { writer.Double(value); } writer.EndArray();
	};
	writer.StartObject(); writer.Key("version"); writer.Int(2);
	writer.Key("layout"); writer.String("babydoll-graybox-1");
	writer.Key("contentRevision");writer.String(state.contentRevision.c_str());writer.Key("checkpointID");writer.String(state.checkpointID.c_str());
	writer.Key("v4State"); writer.String(state.v4State.c_str());
	writer.Key("scenarioState"); writer.String(state.scenarioState.c_str());
	writer.Key("facingYaw");writer.Double(state.facingYaw);
	array("player",{state.playerPosition.x,state.playerPosition.y,state.playerPosition.z,static_cast<double>(state.playerLastFoot),static_cast<double>(state.progress.stage)});
	array("hands",{static_cast<double>(state.hands[0]),static_cast<double>(state.hands[1])});
	array("door",{state.door.locked?1.0:0.0,state.door.targetOpen?1.0:0.0,state.door.opening});
	array("heart",{state.heart.bpm,state.heart.sprintTime,state.heart.calmingTime,state.heart.calmingStart,state.heart.wasCalming?1.0:0.0});
	const auto motion=state.monster.movement.CaptureMotion();
	array("motion",{motion.position.x,motion.position.y,motion.position.z,motion.yaw,motion.turnVelocity,motion.linearSpeed,motion.actualSpeed});
	const auto& ai=state.monster;
	array("ai",{static_cast<double>(ai.state),static_cast<double>(ai.action),static_cast<double>(ai.patrolIndex),ai.stateTime,ai.actionTime,ai.hiddenTime,ai.unreachableTime,ai.resumeAfterRoar?1.0:0.0,ai.destination.x,ai.destination.y,ai.destination.z});
	writer.Key("sequence"); writer.Uint64(state.soundSequence);
	if (ai.deferredSound)
	{
		const auto& s=*ai.deferredSound;
		array("deferred",{s.position.x,s.position.y,s.position.z,s.radius,static_cast<double>(s.kind),static_cast<double>(s.floor),s.player?1.0:0.0,static_cast<double>(s.sequence),s.crossFloor?1.0:0.0,s.ignoreRadius?1.0:0.0,static_cast<double>(s.priority),s.reaction?static_cast<double>(*s.reaction):-1.0});
	}
	writer.Key("tables"); writer.StartArray();
	for (const auto& table:state.tables) { writer.StartArray(); writer.Int(table.remainingUses); writer.Bool(table.broken); writer.EndArray(); }
	writer.EndArray();
    writer.Key("gameplay");writer.StartArray();
	for (const auto& item : state.gameplay)
	{
		writer.StartObject();
		writer.Key("id"); writer.String(item.id.c_str());
		writer.Key("acquired"); writer.Bool(item.acquired);
		writer.Key("destroyed"); writer.Bool(item.destroyed);
		array("worldPosition", {item.worldPosition.x, item.worldPosition.y, item.worldPosition.z});
		array("door", {item.door.locked ? 1.0 : 0.0, item.door.targetOpen ? 1.0 : 0.0, item.door.opening});
		// v5 5.1.3: keycard first unlock, knocks landed, broken (older saves omit it).
		array("doorState", {item.door.unlockedOnce ? 1.0 : 0.0, static_cast<double>(item.door.knocks), item.door.broken ? 1.0 : 0.0});
		writer.Key("uses"); writer.Int(item.hiding.remainingUses);
		writer.Key("broken"); writer.Bool(item.hiding.broken);
		if (item.lurePlaced) { writer.Key("lurePlaced"); writer.Bool(true); } // older saves omit it
		if (item.lureRemaining > 0)
		{
			array("lure", {item.lurePosition.x, item.lurePosition.y, item.lurePosition.z,
				item.lureDirection.x, item.lureDirection.y, item.lureDirection.z, item.lureRemaining});
		}
		writer.EndObject();
	}
    writer.EndArray(); writer.Key("props"); writer.StartArray();
	for (const auto& prop:state.props)
	{
		writer.StartArray();
		for (float v:{prop.position.x,prop.position.y,prop.position.z,prop.rotation.x,prop.rotation.y,prop.rotation.z,prop.rotation.w,prop.scale.x,prop.scale.y,prop.scale.z}) { writer.Double(v); }
		writer.EndArray();
	}
	writer.EndArray(); writer.EndObject();
	return {buffer.GetString(), buffer.GetSize()};
}

bool WritePrototypeCheckpoint(const std::filesystem::path& path, const PrototypeCheckpoint& state)
{
	const std::string json = EncodePrototypeCheckpoint(state);
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(),error);
	if (error) { return false; }
	const std::filesystem::path temporary=path.wstring()+L".tmp";
	std::ofstream output(temporary,std::ios::binary|std::ios::trunc);
	if (!output) { return false; }
	output.write(json.data(),static_cast<std::streamsize>(json.size())); output.close();
	if (!output) { return false; }
	return MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
}

bool ReadPrototypeCheckpoint(const std::filesystem::path& path, PrototypeCheckpoint& output)
{
	std::error_code error;
	const auto size=std::filesystem::file_size(path,error);
	if (error || size>1024*1024) { return false; }
	std::ifstream input(path,std::ios::binary);
	const std::string json((std::istreambuf_iterator<char>(input)),{});
	return DecodePrototypeCheckpoint(json, output);
}

bool DecodePrototypeCheckpoint(std::string_view json, PrototypeCheckpoint& output)
{
	if (json.size() > 1024 * 1024) { return false; }
	rapidjson::Document d; d.Parse(json.data(), json.size());
	if (d.HasParseError() || !d.IsObject() || !d.HasMember("version") || !d["version"].IsInt() || d["version"].GetInt()!=2
		|| !d.HasMember("layout") || !d["layout"].IsString() || std::string_view(d["layout"].GetString())!="babydoll-graybox-1") { return false; }
	const auto valid = [&](const char* name, unsigned count)
	{
		if (!d.HasMember(name) || !d[name].IsArray() || d[name].Size()!=count) { return false; }
		for (const auto& n:d[name].GetArray()) { if (!n.IsNumber() || !std::isfinite(n.GetDouble()) || std::abs(n.GetDouble())>10000000.0) { return false; } }
		return true;
	};
	if (!valid("player",5)||!valid("hands",2)||!valid("door",3)||!valid("heart",5)||!valid("motion",7)||!valid("ai",11)) { return false; }
	const auto integer=[](const rapidjson::Value& v,int low,int high) { const double n=v.GetDouble(); return n>=low&&n<=high&&std::floor(n)==n; };
	if (!integer(d["player"][3],-1,1)||!integer(d["player"][4],0,3)||!integer(d["hands"][0],0,65535)||!integer(d["hands"][1],0,65535)
		|| !integer(d["door"][0],0,1)||!integer(d["door"][1],0,1)||d["door"][2].GetDouble()<0||d["door"][2].GetDouble()>1
		||!integer(d["ai"][0],0,2)||!integer(d["ai"][1],0,5)||!integer(d["ai"][2],0,4095)||!integer(d["ai"][7],0,1)
		||d["heart"][0].GetDouble()<1||d["heart"][0].GetDouble()>300||!integer(d["heart"][4],0,1)
		||!d.HasMember("sequence")||!d["sequence"].IsUint64()) { return false; }
	PrototypeCheckpoint state;
	if(d.HasMember("scenarioState")){if(!d["scenarioState"].IsString())return false;state.scenarioState=d["scenarioState"].GetString();}
	if(d.HasMember("facingYaw")){if(!d["facingYaw"].IsNumber()||!std::isfinite(d["facingYaw"].GetDouble())||std::abs(d["facingYaw"].GetDouble())>360.0)return false;state.facingYaw=d["facingYaw"].GetFloat();}
	if(d.HasMember("contentRevision")){if(!d["contentRevision"].IsString())return false;state.contentRevision=d["contentRevision"].GetString();}
	if(d.HasMember("checkpointID")){if(!d["checkpointID"].IsString())return false;state.checkpointID=d["checkpointID"].GetString();}
	const auto vector=[](const rapidjson::Value& a,unsigned offset=0) { return Vector3{a[offset].GetFloat(),a[offset+1].GetFloat(),a[offset+2].GetFloat()}; };
	state.playerPosition=vector(d["player"]); state.playerLastFoot=static_cast<int>(d["player"][3].GetDouble()); state.progress.stage=static_cast<EscapeStage>(static_cast<int>(d["player"][4].GetDouble()));
	state.hands={static_cast<int>(d["hands"][0].GetDouble()),static_cast<int>(d["hands"][1].GetDouble())};
	if (state.hands[0]!=0 && state.hands[0]==state.hands[1]) { return false; }
	state.door={d["door"][0].GetDouble()!=0,d["door"][1].GetDouble()!=0,d["door"][2].GetFloat()};
	state.heart={d["heart"][0].GetFloat(),d["heart"][1].GetFloat(),d["heart"][2].GetFloat(),d["heart"][3].GetFloat(),d["heart"][4].GetDouble()!=0};
	state.monster.movement.RestoreMotion({vector(d["motion"]),d["motion"][3].GetFloat(),d["motion"][4].GetFloat(),d["motion"][5].GetFloat(),d["motion"][6].GetFloat()});
	state.monsterPosition=state.monster.movement.GetPosition();
	state.monster.state=static_cast<StitchState>(static_cast<int>(d["ai"][0].GetDouble())); state.monster.action=static_cast<StitchAction>(static_cast<int>(d["ai"][1].GetDouble()));
	state.monster.patrolIndex=static_cast<int>(d["ai"][2].GetDouble()); state.monster.stateTime=d["ai"][3].GetFloat(); state.monster.actionTime=d["ai"][4].GetFloat();
	state.monster.hiddenTime=d["ai"][5].GetFloat(); state.monster.unreachableTime=d["ai"][6].GetFloat(); state.monster.resumeAfterRoar=d["ai"][7].GetDouble()!=0; state.monster.destination=vector(d["ai"],8);
	state.soundSequence=d["sequence"].GetUint64();
	if (d.HasMember("deferred"))
	{
		if (!valid("deferred",12)||!integer(d["deferred"][4],0,5)||!integer(d["deferred"][5],-10,10)||!integer(d["deferred"][6],0,1)||!integer(d["deferred"][8],0,1)||!integer(d["deferred"][9],0,1)||!integer(d["deferred"][11],-1,2)||d["deferred"][7].GetDouble()<0) { return false; }
		const auto& a=d["deferred"];
		SoundStimulus s{vector(a),a[3].GetFloat(),static_cast<SoundKind>(static_cast<int>(a[4].GetDouble())),static_cast<int>(a[5].GetDouble()),a[6].GetDouble()!=0,static_cast<std::uint64_t>(a[7].GetDouble()),a[8].GetDouble()!=0,a[9].GetDouble()!=0,static_cast<int>(a[10].GetDouble())};
		if (a[11].GetDouble()>=0) { s.reaction=static_cast<StitchState>(static_cast<int>(a[11].GetDouble())); }
		state.monster.deferredSound=s;
	}
	if (!d.HasMember("tables")||!d["tables"].IsArray()||d["tables"].Size()>64||!d.HasMember("props")||!d["props"].IsArray()||d["props"].Size()>64) { return false; }
	state.tables.resize(d["tables"].Size());
	for (unsigned index=0;index<d["tables"].Size();++index)
	{
		const auto& row=d["tables"][index];
		if (!row.IsArray()||row.Size()!=2||!row[0].IsInt()||row[0].GetInt()<0||row[0].GetInt()>1000||!row[1].IsBool()) { return false; }
		state.tables[index]={row[0].GetInt(),row[1].GetBool()};
	}
	for (const auto& row:d["props"].GetArray())
	{
		if (!row.IsArray()||row.Size()!=10) { return false; }
		for (const auto& n:row.GetArray()) { if (!n.IsNumber()||!std::isfinite(n.GetDouble())||std::abs(n.GetDouble())>100000.0) { return false; } }
		Transform t; t.position=vector(row); t.rotation={row[3].GetFloat(),row[4].GetFloat(),row[5].GetFloat(),row[6].GetFloat()}; t.scale=vector(row,7);
		const float norm=t.rotation.x*t.rotation.x+t.rotation.y*t.rotation.y+t.rotation.z*t.rotation.z+t.rotation.w*t.rotation.w;
		if (std::abs(norm-1.0f)>0.001f||t.scale.x<=0||t.scale.y<=0||t.scale.z<=0) { return false; }
		state.props.push_back(t);
	}
	if(d.HasMember("gameplay"))
    {
        if(!d["gameplay"].IsArray()||d["gameplay"].Size()>4096)return false;
        std::set<std::string> ids;
        for(const auto& v:d["gameplay"].GetArray())
        {
            if(!v.IsObject()||!v.HasMember("id")||!v["id"].IsString()||!v.HasMember("acquired")||!v["acquired"].IsBool()||!v.HasMember("door")||!v["door"].IsArray()||v["door"].Size()!=3||!v.HasMember("uses")||!v["uses"].IsInt()||v["uses"].GetInt()<0||v["uses"].GetInt()>1000||!v.HasMember("broken")||!v["broken"].IsBool())return false;
            const auto& door=v["door"];for(const auto& n:door.GetArray())if(!n.IsNumber()||!std::isfinite(n.GetDouble()))return false;
            if(!integer(door[0],0,1)||!integer(door[1],0,1)||door[2].GetDouble()<0||door[2].GetDouble()>1)return false;
            ContentGameplaySnapshot item;item.id=v["id"].GetString();if(item.id.empty()||item.id.size()>256||!ids.insert(item.id).second)return false;
			item.acquired = v["acquired"].GetBool();
			item.door = {door[0].GetDouble() != 0, door[1].GetDouble() != 0, door[2].GetFloat()};
			if (v.HasMember("doorState"))
			{
				const auto& extra = v["doorState"];
				if (!extra.IsArray() || extra.Size() != 3) { return false; }
				for (const auto& n : extra.GetArray()) { if (!n.IsNumber() || !std::isfinite(n.GetDouble())) { return false; } }
				if (!integer(extra[0], 0, 1) || !integer(extra[1], 0, 1000) || !integer(extra[2], 0, 1)) { return false; }
				item.door.unlockedOnce = extra[0].GetDouble() != 0;
				item.door.knocks = static_cast<int>(extra[1].GetDouble());
				item.door.broken = extra[2].GetDouble() != 0;
			}
			item.hiding = {v["uses"].GetInt(), v["broken"].GetBool()};
			if (v.HasMember("lure"))
			{
				const auto& lure = v["lure"];
				if (!lure.IsArray() || lure.Size() != 7) { return false; }
				for (const auto& value : lure.GetArray())
				{
					if (!value.IsNumber() || !std::isfinite(value.GetDouble()) || std::abs(value.GetDouble()) > 100000.0) { return false; }
				}
				item.lurePosition = vector(lure);
				item.lureDirection = vector(lure, 3);
				item.lureRemaining = lure[6].GetFloat();
				// Per-lure timing (sound end, distance / speed) may run long.
				if (item.lureRemaining <= 0 || item.lureRemaining > 20000 || std::abs(item.lureDirection.y) > 0.001f
					|| std::abs(item.lureDirection.Length() - 1.0f) > 0.01f) { return false; }
			}
			if (v.HasMember("lurePlaced"))
			{
				if (!v["lurePlaced"].IsBool()) { return false; }
				item.lurePlaced = v["lurePlaced"].GetBool();
			}
			state.gameplay.push_back(std::move(item));
        }
    }
    if (d.HasMember("v4State")) { if (!d["v4State"].IsString()) { return false; } state.v4State = d["v4State"].GetString(); }
	if (d.HasMember("gameplay"))
	{
		for (rapidjson::SizeType i = 0; i < d["gameplay"].Size(); ++i)
		{
			const auto& row = d["gameplay"][i];
			if (row.HasMember("destroyed")) { if (!row["destroyed"].IsBool()) { return false; } state.gameplay[i].destroyed = row["destroyed"].GetBool(); }
			if (row.HasMember("worldPosition"))
			{
				const auto& value = row["worldPosition"];
				if (!value.IsArray() || value.Size() != 3) { return false; }
				for (const auto& n : value.GetArray()) { if (!n.IsNumber() || !std::isfinite(n.GetFloat()) || std::abs(n.GetFloat()) > 100000) { return false; } }
				state.gameplay[i].worldPosition = {value[0].GetFloat(), value[1].GetFloat(), value[2].GetFloat()};
			}
		}
	}
	state.valid=true; output=std::move(state); return true;
}
