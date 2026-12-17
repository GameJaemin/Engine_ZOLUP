#include "Renderer/MaterialFile.h"

#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Renderer/FurMaterialFields.h"
#include "Renderer/ToonShadeFields.h"
#include "Scene/SnapshotJson.h"

#include "rapidjson/document.h"
#include "rapidjson/error/en.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	void LogFailure(std::string_view pathText, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "Material", std::format("{}: {}", pathText, reason));
	}

	/** 0부터 1까지의 유한한 숫자면 그 값을, 아니면 nullopt를 반환한다. */
	std::optional<float> ReadUnitFloat(const rapidjson::Value& value)
	{
		if (!value.IsNumber()) { return std::nullopt; }

		const double number = value.GetDouble();
		if (!std::isfinite(number) || number < 0.0 || number > 1.0) { return std::nullopt; }
		return static_cast<float>(number);
	}

	/** float로 담을 수 있는 0 이상의 유한한 숫자면 그 값을, 아니면 nullopt를 반환한다. */
	std::optional<float> ReadNonNegativeFloat(const rapidjson::Value& value)
	{
		if (!value.IsNumber()) { return std::nullopt; }

		const double number = value.GetDouble();
		if (!std::isfinite(number) || number < 0.0 || number > static_cast<double>(FLT_MAX)) { return std::nullopt; }
		return static_cast<float>(number);
	}

	/** 0부터 1까지의 숫자 3개로 된 배열이면 Vector3를, 아니면 nullopt를 반환한다. */
	std::optional<Vector3> ReadUnitVector3(const rapidjson::Value& value)
	{
		if (!value.IsArray() || value.Size() != 3) { return std::nullopt; }

		const std::optional<float> x = ReadUnitFloat(value[0]);
		const std::optional<float> y = ReadUnitFloat(value[1]);
		const std::optional<float> z = ReadUnitFloat(value[2]);
		if (!x.has_value() || !y.has_value() || !z.has_value()) { return std::nullopt; }
		return Vector3{ *x, *y, *z };
	}

	/** 비어 있지 않은 저장소 루트 기준 상대 경로면 그 값을, 절대 경로나 루트 밖 경로면 nullopt를 반환한다. */
	std::optional<std::string> ReadRelativePath(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text.empty() || text.find('\0') != std::string_view::npos) { return std::nullopt; }

		const std::filesystem::path path(std::u8string(text.begin(), text.end()));
		const std::filesystem::path normalizedPath = path.lexically_normal();
		const bool goesOutsideRoot = normalizedPath.begin() != normalizedPath.end() && *normalizedPath.begin() == "..";
		if (path.has_root_path() || goesOutsideRoot) { return std::nullopt; }
		return std::string(text);
	}

	/** "Opaque" 또는 "Blend"면 그 값을, 아니면 nullopt를 반환한다. */
	std::optional<MaterialAlphaMode> ReadAlphaMode(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "Opaque") { return MaterialAlphaMode::Opaque; }
		if (text == "Blend") { return MaterialAlphaMode::Blend; }
		return std::nullopt;
	}

	/** "DefaultLit" 또는 "Fur"면 그 값을, 아니면 nullopt를 반환한다. */
	std::optional<MaterialShadingModel> ReadShadingModel(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "DefaultLit") { return MaterialShadingModel::DefaultLit; }
		if (text == "Fur") { return MaterialShadingModel::Fur; }
		if (text == "Toon") { return MaterialShadingModel::Toon; }
		return std::nullopt;
	}

	/** 읽은 값을 target에 넣는다. 값이 없거나(잘못된 값), target에 이미 값이 있으면(같은 항목 반복) false를 반환한다. */
	template <typename T>
	bool Assign(std::optional<T>& target, std::optional<T> value)
	{
		if (target.has_value() || !value.has_value()) { return false; }
		target = std::move(value);
		return true;
	}

	/**
	 * 일부 셰이딩 모델만 쓰는 항목의 목록이다. 모든 모델이 같이 쓰는 base, 색상, 노멀, ORM 텍스처와 baseColor, roughness, metallic은 들어 있지 않다.
	 * visit(파일 이름, 쓰는 모델 목록, 항목)을 항목마다 부른다. 검사와 지우기가 같은 목록을 쓰도록 한 곳에 둔다.
	 */
	template <typename Definition, typename Visit>
	void ForEachShadingModelValue(Definition& definition, Visit&& visit)
	{
		using Model = MaterialShadingModel;
		visit("emissiveTexture", { Model::DefaultLit, Model::Toon }, definition.emissiveTexturePath);
		visit("emissiveStrength", { Model::DefaultLit, Model::Toon }, definition.emissiveStrength);
		visit("pixelShader", { Model::DefaultLit }, definition.pixelShaderPath);
		visit("alphaMode", { Model::DefaultLit }, definition.alphaMode);
		visit("baseColorAlpha", { Model::DefaultLit }, definition.baseColorAlpha);
		visit("furMaskTexture", { Model::Fur }, definition.furMaskTexturePath);
		visit("fur", { Model::Fur }, definition.fur);
		visit("toon", { Model::Fur, Model::Toon }, definition.toon);
	}

	/** 값 객체("fur", "toon") 항목의 파일 이름과 멤버다. 읽기와 쓰기가 같은 목록을 쓴다. */
	template <typename Owner, typename Value>
	struct ObjectMember
	{
		const char* name;
		Value Owner::* member;
	};

	// 털 값이다. lightingStyle, shadowCast, selfShadow는 문자열이라 따로 다룬다.
	using Fur = FurMaterialParameters;
	template <typename Value>
	using FurMember = ObjectMember<Fur, Value>;
	constexpr FurMember<float> FurFloatMembers[] = {
		{ "length", &Fur::length }, { "densityU", &Fur::densityU }, { "densityV", &Fur::densityV }, { "thickness", &Fur::thickness },
		{ "minLength", &Fur::minLength }, { "bendCurve", &Fur::bendCurve }, { "body", &Fur::body }, { "tipSharp", &Fur::tipSharp },
		{ "scatter", &Fur::scatter }, { "fineDensity", &Fur::fineDensity }, { "fineVariation", &Fur::fineVariation },
		{ "rootDarkness", &Fur::rootDarkness }, { "colorJitter", &Fur::colorJitter }, { "wrap", &Fur::wrap },
		{ "shadeJitter", &Fur::shadeJitter }, { "backStrength", &Fur::backStrength }, { "backPower", &Fur::backPower },
		{ "stiffness", &Fur::stiffness }, { "damping", &Fur::damping },
	};
	constexpr FurMember<Vector3> FurVectorMembers[] = {
		{ "rootColor", &Fur::rootColor }, { "tipColor", &Fur::tipColor },
		{ "gravity", &Fur::gravity }, { "comb", &Fur::comb },
	};
	constexpr FurMember<int> FurIntMembers[] = { { "shellCount", &Fur::shellCount } };
	constexpr FurMember<bool> FurBoolMembers[] = { { "multiplyBaseColorTexture", &Fur::multiplyBaseColorTexture } };

	// 툰 명암 값이다.
	using Toon = ToonShadeParameters;
	template <typename Value>
	using ToonMember = ObjectMember<Toon, Value>;
	constexpr ToonMember<float> ToonFloatMembers[] = {
		{ "shadeStrength", &Toon::shadeStrength }, { "shadeThreshold", &Toon::shadeThreshold }, { "shadeSoftness", &Toon::shadeSoftness },
		{ "envAmount", &Toon::envAmount }, { "rimStrength", &Toon::rimStrength }, { "rimPower", &Toon::rimPower },
		{ "specStrength", &Toon::specStrength }, { "ambient", &Toon::ambient },
	};
	constexpr ToonMember<Vector3> ToonVectorMembers[] = { { "shadeColor", &Toon::shadeColor } };

	std::optional<float> ReadFiniteFloat(const rapidjson::Value& value)
	{
		if (!value.IsNumber()) { return std::nullopt; }

		const double number = value.GetDouble();
		if (!std::isfinite(number) || std::abs(number) > static_cast<double>(FLT_MAX)) { return std::nullopt; }
		return static_cast<float>(number);
	}

	std::optional<Vector3> ReadFiniteVector3(const rapidjson::Value& value)
	{
		if (!value.IsArray() || value.Size() != 3) { return std::nullopt; }

		const std::optional<float> x = ReadFiniteFloat(value[0]);
		const std::optional<float> y = ReadFiniteFloat(value[1]);
		const std::optional<float> z = ReadFiniteFloat(value[2]);
		if (!x.has_value() || !y.has_value() || !z.has_value()) { return std::nullopt; }
		return Vector3{ *x, *y, *z };
	}

	std::optional<int> ReadInt(const rapidjson::Value& value)
	{
		if (!value.IsInt()) { return std::nullopt; }
		return value.GetInt();
	}

	std::optional<bool> ReadBool(const rapidjson::Value& value)
	{
		if (!value.IsBool()) { return std::nullopt; }
		return value.GetBool();
	}

	/** name이 members에 있으면 읽어 owner에 넣고 true를, 없으면 false를 반환한다. 읽기에 실패하면 outValid를 false로 둔다. */
	template <typename Owner, typename Value, typename Reader>
	bool ReadObjectMember(std::span<const ObjectMember<Owner, Value>> members, std::string_view name, const rapidjson::Value& value, Reader reader, Owner& owner, bool& outValid)
	{
		const auto found = std::ranges::find_if(members, [name](const ObjectMember<Owner, Value>& member) { return name == member.name; });
		if (found == members.end()) { return false; }

		const std::optional<Value> read = reader(value);
		outValid = read.has_value();
		if (outValid) { owner.*(found->member) = *read; }
		return true;
	}

	/** "fur" 객체를 읽는다. 빠진 항목은 기본값이고, 모르는 항목, 반복, 타입이나 범위가 틀린 값이면 로그를 남기고 nullopt를 반환한다. */
	std::optional<Fur> ReadFurObject(const rapidjson::Value& value, std::string_view pathText)
	{
		if (!value.IsObject())
		{
			LogFailure(pathText, "'fur' must be an object");
			return std::nullopt;
		}

		Fur fur;
		std::vector<std::string_view> readNames;
		for (const auto& member : value.GetObject())
		{
			const std::string_view name(member.name.GetString(), member.name.GetStringLength());
			if (std::ranges::find(readNames, name) != readNames.end())
			{
				LogFailure(pathText, std::format("'fur.{}' appears more than once", name));
				return std::nullopt;
			}
			readNames.push_back(name);

			bool valid = false;
			bool known = ReadObjectMember<Fur, float>(FurFloatMembers, name, member.value, ReadFiniteFloat, fur, valid)
				|| ReadObjectMember<Fur, Vector3>(FurVectorMembers, name, member.value, ReadFiniteVector3, fur, valid)
				|| ReadObjectMember<Fur, int>(FurIntMembers, name, member.value, ReadInt, fur, valid)
				|| ReadObjectMember<Fur, bool>(FurBoolMembers, name, member.value, ReadBool, fur, valid);
			if (!known && name == "lightingStyle")
			{
				known = true;
				const std::string_view text = member.value.IsString() ? std::string_view(member.value.GetString(), member.value.GetStringLength()) : std::string_view();
				valid = text == "Lit" || text == "Toon";
				if (valid) { fur.lightingStyle = text == "Toon" ? FurLightingStyle::Toon : FurLightingStyle::Lit; }
			}
			if (!known && name == "shadowCast")
			{
				known = true;
				const std::string_view text = member.value.IsString() ? std::string_view(member.value.GetString(), member.value.GetStringLength()) : std::string_view();
				valid = text == "Full" || text == "Body";
				if (valid) { fur.shadowCast = text == "Body" ? FurShadowCast::Body : FurShadowCast::Full; }
			}
			if (!known && name == "selfShadow")
			{
				known = true;
				const std::string_view text = member.value.IsString() ? std::string_view(member.value.GetString(), member.value.GetStringLength()) : std::string_view();
				valid = text == "Full" || text == "Body";
				if (valid) { fur.selfShadow = text == "Body" ? FurSelfShadow::Body : FurSelfShadow::Full; }
			}

			if (!known)
			{
				LogFailure(pathText, std::format("unknown member 'fur.{}'", name));
				return std::nullopt;
			}
			if (!valid)
			{
				LogFailure(pathText, std::format("'fur.{}' has an invalid value", name));
				return std::nullopt;
			}
		}

		if (const std::optional<std::string_view> invalidField = FindInvalidFurMaterialField(fur))
		{
			LogFailure(pathText, std::format("'fur.{}' is out of range", *invalidField));
			return std::nullopt;
		}
		return fur;
	}

	/** "toon" 객체를 읽는다. 빠진 항목은 기본값이고, 모르는 항목, 반복, 타입이나 범위가 틀린 값이면 로그를 남기고 nullopt를 반환한다. */
	std::optional<Toon> ReadToonObject(const rapidjson::Value& value, std::string_view pathText)
	{
		if (!value.IsObject())
		{
			LogFailure(pathText, "'toon' must be an object");
			return std::nullopt;
		}

		Toon toon;
		std::vector<std::string_view> readNames;
		for (const auto& member : value.GetObject())
		{
			const std::string_view name(member.name.GetString(), member.name.GetStringLength());
			if (std::ranges::find(readNames, name) != readNames.end())
			{
				LogFailure(pathText, std::format("'toon.{}' appears more than once", name));
				return std::nullopt;
			}
			readNames.push_back(name);

			bool valid = false;
			const bool known = ReadObjectMember<Toon, float>(ToonFloatMembers, name, member.value, ReadFiniteFloat, toon, valid)
				|| ReadObjectMember<Toon, Vector3>(ToonVectorMembers, name, member.value, ReadFiniteVector3, toon, valid);
			if (!known)
			{
				LogFailure(pathText, std::format("unknown member 'toon.{}'", name));
				return std::nullopt;
			}
			if (!valid)
			{
				LogFailure(pathText, std::format("'toon.{}' has an invalid value", name));
				return std::nullopt;
			}
		}

		if (const std::optional<std::string_view> invalidField = FindInvalidToonShadeField(toon))
		{
			LogFailure(pathText, std::format("'toon.{}' is out of range", *invalidField));
			return std::nullopt;
		}
		return toon;
	}

	rapidjson::Value MakeVector3Json(const Vector3& value, rapidjson::Document::AllocatorType& allocator)
	{
		rapidjson::Value array(rapidjson::kArrayType);
		array.PushBack(ToJsonNumber(value.x), allocator).PushBack(ToJsonNumber(value.y), allocator).PushBack(ToJsonNumber(value.z), allocator);
		return array;
	}

	rapidjson::Value MakeFurJson(const Fur& fur, rapidjson::Document::AllocatorType& allocator)
	{
		rapidjson::Value object(rapidjson::kObjectType);
		for (const FurMember<int>& member : FurIntMembers) { object.AddMember(rapidjson::StringRef(member.name), fur.*(member.member), allocator); }
		for (const FurMember<float>& member : FurFloatMembers) { object.AddMember(rapidjson::StringRef(member.name), ToJsonNumber(fur.*(member.member)), allocator); }
		for (const FurMember<Vector3>& member : FurVectorMembers) { object.AddMember(rapidjson::StringRef(member.name), MakeVector3Json(fur.*(member.member), allocator), allocator); }
		for (const FurMember<bool>& member : FurBoolMembers) { object.AddMember(rapidjson::StringRef(member.name), fur.*(member.member), allocator); }
		object.AddMember("lightingStyle", rapidjson::StringRef(fur.lightingStyle == FurLightingStyle::Toon ? "Toon" : "Lit"), allocator);
		object.AddMember("shadowCast", rapidjson::StringRef(fur.shadowCast == FurShadowCast::Body ? "Body" : "Full"), allocator);
		object.AddMember("selfShadow", rapidjson::StringRef(fur.selfShadow == FurSelfShadow::Body ? "Body" : "Full"), allocator);
		return object;
	}

	rapidjson::Value MakeToonJson(const Toon& toon, rapidjson::Document::AllocatorType& allocator)
	{
		rapidjson::Value object(rapidjson::kObjectType);
		for (const ToonMember<float>& member : ToonFloatMembers) { object.AddMember(rapidjson::StringRef(member.name), ToJsonNumber(toon.*(member.member)), allocator); }
		for (const ToonMember<Vector3>& member : ToonVectorMembers) { object.AddMember(rapidjson::StringRef(member.name), MakeVector3Json(toon.*(member.member), allocator), allocator); }
		return object;
	}
}

std::optional<std::string_view> FindValueUnusedByShadingModel(const MaterialFileDefinition& definition)
{
	const MaterialShadingModel model = definition.shadingModel.value_or(MaterialShadingModel::DefaultLit);
	std::optional<std::string_view> unused;
	ForEachShadingModelValue(definition, [model, &unused](std::string_view name, std::initializer_list<MaterialShadingModel> usedBy, const auto& value)
	{
		if (!unused.has_value() && std::ranges::find(usedBy, model) == usedBy.end() && value.has_value()) { unused = name; }
	});
	return unused;
}

void RemoveValuesUnusedByShadingModel(MaterialFileDefinition& definition)
{
	const MaterialShadingModel model = definition.shadingModel.value_or(MaterialShadingModel::DefaultLit);
	ForEachShadingModelValue(definition, [model](std::string_view, std::initializer_list<MaterialShadingModel> usedBy, auto& value)
	{
		if (std::ranges::find(usedBy, model) == usedBy.end()) { value.reset(); }
	});
}

bool ReadMaterialFileDefinition(const std::filesystem::path& absolutePath, MaterialFileDefinition& outDefinition)
{
	const std::u8string utf8Path = absolutePath.u8string();
	const std::string_view pathText(reinterpret_cast<const char*>(utf8Path.data()), utf8Path.size());

	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(absolutePath, bytes))
	{
		LogFailure(pathText, "could not read material file");
		return false;
	}

	// RapidJSON이 원시 NUL 바이트를 입력 끝으로 처리할 수 있다.
	if (bytes.empty() || std::ranges::find(bytes, std::byte{ 0 }) != bytes.end())
	{
		LogFailure(pathText, "file is empty or contains a raw NUL byte");
		return false;
	}

	rapidjson::Document document;
	document.Parse<rapidjson::kParseValidateEncodingFlag>(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	if (document.HasParseError())
	{
		LogFailure(pathText, std::format("invalid JSON at byte {}: {}", document.GetErrorOffset(), rapidjson::GetParseError_En(document.GetParseError())));
		return false;
	}
	if (!document.IsObject())
	{
		LogFailure(pathText, "JSON root must be an object");
		return false;
	}

	// 사람이 쓰는 고정 형식이라 오타를 조용히 넘기지 않도록 모르는 항목은 실패로 둔다.
	MaterialFileDefinition definition;
	for (const auto& member : document.GetObject())
	{
		const std::string_view name(member.name.GetString(), member.name.GetStringLength());
		const rapidjson::Value& value = member.value;

		bool assigned = false;
		if (name == "base") { assigned = Assign(definition.basePath, ReadRelativePath(value)); }
		else if (name == "baseColorTexture") { assigned = Assign(definition.baseColorTexturePath, ReadRelativePath(value)); }
		else if (name == "normalTexture") { assigned = Assign(definition.normalTexturePath, ReadRelativePath(value)); }
		else if (name == "ormTexture") { assigned = Assign(definition.ormTexturePath, ReadRelativePath(value)); }
		else if (name == "emissiveTexture") { assigned = Assign(definition.emissiveTexturePath, ReadRelativePath(value)); }
		else if (name == "emissiveStrength") { assigned = Assign(definition.emissiveStrength, ReadNonNegativeFloat(value)); }
		else if (name == "pixelShader") { assigned = Assign(definition.pixelShaderPath, ReadRelativePath(value)); }
		else if (name == "baseColor") { assigned = Assign(definition.baseColor, ReadUnitVector3(value)); }
		else if (name == "alphaMode") { assigned = Assign(definition.alphaMode, ReadAlphaMode(value)); }
		else if (name == "baseColorAlpha") { assigned = Assign(definition.baseColorAlpha, ReadUnitFloat(value)); }
		else if (name == "roughness") { assigned = Assign(definition.roughness, ReadUnitFloat(value)); }
		else if (name == "metallic") { assigned = Assign(definition.metallic, ReadUnitFloat(value)); }
		else if (name == "shadingModel") { assigned = Assign(definition.shadingModel, ReadShadingModel(value)); }
		else if (name == "furMaskTexture") { assigned = Assign(definition.furMaskTexturePath, ReadRelativePath(value)); }
		else if (name == "fur")
		{
			// 털 값의 실패 이유는 ReadFurObject가 먼저 남긴다.
			if (definition.fur.has_value())
			{
				LogFailure(pathText, "'fur' appears more than once");
				return false;
			}
			definition.fur = ReadFurObject(value, pathText);
			if (!definition.fur.has_value()) { return false; }
			assigned = true;
		}
		else if (name == "toon")
		{
			// 툰 값의 실패 이유는 ReadToonObject가 먼저 남긴다.
			if (definition.toon.has_value())
			{
				LogFailure(pathText, "'toon' appears more than once");
				return false;
			}
			definition.toon = ReadToonObject(value, pathText);
			if (!definition.toon.has_value()) { return false; }
			assigned = true;
		}
		else
		{
			LogFailure(pathText, std::format("unknown member '{}'", name));
			return false;
		}

		if (!assigned)
		{
			LogFailure(pathText, std::format("'{}' has an invalid value or appears more than once", name));
			return false;
		}
	}

	if (const std::optional<std::string_view> unused = FindValueUnusedByShadingModel(definition))
	{
		LogFailure(pathText, std::format("'{}' is not used by the shading model", *unused));
		return false;
	}

	outDefinition = std::move(definition);
	return true;
}

bool WriteMaterialFileDefinition(const std::filesystem::path& absolutePath, const MaterialFileDefinition& definition)
{
	// 읽기(ReadMaterialFileDefinition)가 거부할 정의는 쓰지 않는다. 저장한 파일을 다시 읽지 못하는 일이 없게 한다.
	const std::string pathText = PathToText(absolutePath);
	if (const std::optional<std::string_view> unused = FindValueUnusedByShadingModel(definition))
	{
		LogFailure(pathText, std::format("'{}' is not used by the shading model and was not written", *unused));
		return false;
	}
	if (definition.emissiveStrength.has_value() && !(*definition.emissiveStrength >= 0.0f && *definition.emissiveStrength <= FLT_MAX))
	{
		LogFailure(pathText, "'emissiveStrength' is out of range and was not written");
		return false;
	}
	if (definition.fur.has_value())
	{
		if (const std::optional<std::string_view> invalidField = FindInvalidFurMaterialField(*definition.fur))
		{
			LogFailure(pathText, std::format("'fur.{}' is out of range and was not written", *invalidField));
			return false;
		}
	}
	if (definition.toon.has_value())
	{
		if (const std::optional<std::string_view> invalidField = FindInvalidToonShadeField(*definition.toon))
		{
			LogFailure(pathText, std::format("'toon.{}' is out of range and was not written", *invalidField));
			return false;
		}
	}

	rapidjson::Document document(rapidjson::kObjectType);
	rapidjson::Document::AllocatorType& allocator = document.GetAllocator();

	// 읽는 쪽과 같은 이름과 순서로 값이 있는 항목만 쓴다.
	const auto addString = [&document, &allocator](const char* name, const std::optional<std::string>& value)
	{
		if (!value.has_value()) { return; }
		document.AddMember(rapidjson::StringRef(name), rapidjson::Value(value->c_str(), static_cast<rapidjson::SizeType>(value->size()), allocator), allocator);
	};
	const auto addFloat = [&document, &allocator](const char* name, const std::optional<float>& value)
	{
		if (!value.has_value()) { return; }
		document.AddMember(rapidjson::StringRef(name), rapidjson::Value(ToJsonNumber(*value)), allocator);
	};

	addString("base", definition.basePath);
	addString("baseColorTexture", definition.baseColorTexturePath);
	addString("normalTexture", definition.normalTexturePath);
	addString("ormTexture", definition.ormTexturePath);
	addString("emissiveTexture", definition.emissiveTexturePath);
	addFloat("emissiveStrength", definition.emissiveStrength);
	addString("pixelShader", definition.pixelShaderPath);
	if (definition.baseColor.has_value())
	{
		rapidjson::Value color(rapidjson::kArrayType);
		color.PushBack(ToJsonNumber(definition.baseColor->x), allocator).PushBack(ToJsonNumber(definition.baseColor->y), allocator).PushBack(ToJsonNumber(definition.baseColor->z), allocator);
		document.AddMember("baseColor", color, allocator);
	}
	if (definition.alphaMode.has_value())
	{
		const char* modeText = *definition.alphaMode == MaterialAlphaMode::Blend ? "Blend" : "Opaque";
		document.AddMember("alphaMode", rapidjson::StringRef(modeText), allocator);
	}
	addFloat("baseColorAlpha", definition.baseColorAlpha);
	addFloat("roughness", definition.roughness);
	addFloat("metallic", definition.metallic);
	if (definition.shadingModel.has_value())
	{
		const char* modelText = "DefaultLit";
		if (*definition.shadingModel == MaterialShadingModel::Fur) { modelText = "Fur"; }
		else if (*definition.shadingModel == MaterialShadingModel::Toon) { modelText = "Toon"; }
		document.AddMember("shadingModel", rapidjson::StringRef(modelText), allocator);
	}
	addString("furMaskTexture", definition.furMaskTexturePath);
	if (definition.fur.has_value()) { document.AddMember("fur", MakeFurJson(*definition.fur, allocator), allocator); }
	if (definition.toon.has_value()) { document.AddMember("toon", MakeToonJson(*definition.toon, allocator), allocator); }

	// 실패 이유는 WriteJsonFile이 남긴다.
	return WriteJsonFile(absolutePath, document, pathText);
}
