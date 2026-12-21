#include "SwiftUsdShellCxxHelpers.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <mutex>
#include <sstream>
#include <string_view>
#include <vector>

#include <TargetConditionals.h>

#include "pxr/usd/sdr/registry.h"
#include "pxr/usd/sdr/shaderProperty.h"
#include "pxr/usd/usd/prim.h"
#include "pxr/usd/usd/relationship.h"
#include "pxr/usd/usdShade/material.h"
#include "pxr/usd/usdShade/materialBindingAPI.h"

#if TARGET_OS_OSX && __has_include("pxr/usdValidation/usdValidation/context.h")
#define SWIFTUSDSHELL_HAS_USDVALIDATION_REGISTRY 1
#include "pxr/base/plug/registry.h"
#include "pxr/base/tf/errorMark.h"
#include "pxr/usdValidation/usdValidation/context.h"
#include "pxr/usdValidation/usdValidation/error.h"
#include "pxr/usdValidation/usdValidation/fixer.h"
#include "pxr/usdValidation/usdValidation/registry.h"
#include "pxr/usdValidation/usdValidation/validator.h"
#else
#define SWIFTUSDSHELL_HAS_USDVALIDATION_REGISTRY 0
#endif

namespace {
    std::string _EscapeJSONString(std::string_view value) {
        std::string result;
        result.reserve(value.size() + 8);
        for (const char ch : value) {
            switch (ch) {
                case '\\': result += "\\\\"; break;
                case '"': result += "\\\""; break;
                case '\b': result += "\\b"; break;
                case '\f': result += "\\f"; break;
                case '\n': result += "\\n"; break;
                case '\r': result += "\\r"; break;
                case '\t': result += "\\t"; break;
                default:
                    if (static_cast<unsigned char>(ch) < 0x20) {
                        constexpr char hex[] = "0123456789abcdef";
                        result += "\\u00";
                        result += hex[(ch >> 4) & 0x0f];
                        result += hex[ch & 0x0f];
                    } else {
                        result += ch;
                    }
            }
        }
        return result;
    }

    void _AppendJSONString(std::ostringstream &stream, std::string_view value) {
        stream << '"' << _EscapeJSONString(value) << '"';
    }

    void _AppendJSONField(std::ostringstream &stream, std::string_view name, std::string_view value) {
        stream << '"' << name << "\":";
        _AppendJSONString(stream, value);
    }

    std::string _ErrorJSON(std::string_view message) {
        std::ostringstream stream;
        stream << "{\"ok\":false,";
        _AppendJSONField(stream, "error", message);
        stream << '}';
        return stream.str();
    }

    std::string _FirstTargetPath(const pxr::UsdRelationship &relationship) {
        if (!relationship.IsValid()) {
            return "";
        }
        pxr::SdfPathVector targets;
        if (!relationship.GetTargets(&targets) || targets.empty()) {
            return "";
        }
        return targets.front().GetAsString();
    }

    std::string _BindingStrength(const pxr::UsdRelationship &relationship) {
        if (!relationship.IsValid()) {
            return "";
        }
        return pxr::UsdShadeMaterialBindingAPI::GetMaterialBindingStrength(relationship).GetString();
    }

    std::string _SerializeBridgeIssue(std::string_view message) {
        std::ostringstream stream;
        stream << "[{\"name\":\"BridgeError\",";
        stream << "\"identifier\":\"swiftUsd:ValidationBridge.BridgeError\",";
        stream << "\"severity\":\"error\",";
        stream << "\"message\":";
        _AppendJSONString(stream, message);
        stream << ",\"validatorName\":\"swiftUsd:ValidationBridge\",";
        stream << "\"sites\":[]}]";
        return stream.str();
    }

#if SWIFTUSDSHELL_HAS_USDVALIDATION_REGISTRY
    pxr::TfTokenVector _ToTfTokenVector(const std::vector<std::string> &strings) {
        pxr::TfTokenVector result;
        result.reserve(strings.size());
        for (const auto &entry : strings) {
            result.emplace_back(entry);
        }
        return result;
    }

    std::string _ErrorSeverityString(pxr::UsdValidationErrorType severity) {
        switch (severity) {
            case pxr::UsdValidationErrorType::Error: return "error";
            case pxr::UsdValidationErrorType::Warn: return "warning";
            case pxr::UsdValidationErrorType::Info: return "info";
            case pxr::UsdValidationErrorType::None: return "none";
        }
    }

    void _EnsureValidationRegistryLoaded() {
        static std::once_flag flag;
        std::call_once(flag, [] {
            pxr::PlugRegistry::GetInstance().GetAllPlugins();
            pxr::UsdValidationRegistry::GetInstance().GetOrLoadAllValidators();
        });
    }

    std::string _SiteKind(const pxr::UsdValidationErrorSite &site) {
        if (site.IsPrim()) { return "prim"; }
        if (site.IsProperty()) { return "property"; }
        if (site.IsValidSpecInLayer()) { return "layerSpec"; }
        return "unknown";
    }

    std::string _SiteObjectPath(const pxr::UsdValidationErrorSite &site) {
        if (site.IsPrim()) { return site.GetPrim().GetPath().GetAsString(); }
        if (site.IsProperty()) { return site.GetProperty().GetPath().GetAsString(); }
        if (const auto primSpec = site.GetPrimSpec()) { return primSpec->GetPath().GetAsString(); }
        if (const auto propertySpec = site.GetPropertySpec()) { return propertySpec->GetPath().GetAsString(); }
        return {};
    }

    void _AppendSites(std::ostringstream &stream, const pxr::UsdValidationErrorSites &sites) {
        stream << '[';
        bool isFirst = true;
        for (const auto &site : sites) {
            if (!isFirst) { stream << ','; }
            isFirst = false;
            stream << "{\"kind\":";
            _AppendJSONString(stream, _SiteKind(site));
            stream << ",\"objectPath\":";
            _AppendJSONString(stream, _SiteObjectPath(site));
            stream << ",\"layerIdentifier\":";
            if (const auto &layer = site.GetLayer()) {
                _AppendJSONString(stream, layer->GetIdentifier());
            } else {
                stream << "null";
            }
            stream << '}';
        }
        stream << ']';
    }

    std::string _SerializeErrors(
        const pxr::UsdValidationErrorVector &errors,
        const pxr::TfErrorMark &errorMark
    ) {
        std::ostringstream stream;
        stream << '[';
        bool isFirst = true;
        for (const auto &error : errors) {
            if (!isFirst) { stream << ','; }
            isFirst = false;
            stream << "{\"name\":";
            _AppendJSONString(stream, error.GetName().GetString());
            stream << ",\"identifier\":";
            _AppendJSONString(stream, error.GetIdentifier().GetString());
            stream << ",\"severity\":";
            _AppendJSONString(stream, _ErrorSeverityString(error.GetType()));
            stream << ",\"message\":";
            _AppendJSONString(stream, error.GetMessage());
            stream << ",\"validatorName\":";
            if (const auto *validator = error.GetValidator()) {
                _AppendJSONString(stream, validator->GetMetadata().name.GetString());
            } else {
                stream << "null";
            }
            stream << ",\"sites\":";
            _AppendSites(stream, error.GetSites());
            stream << '}';
        }
        for (auto iterator = errorMark.GetBegin(); iterator != errorMark.GetEnd(); ++iterator) {
            if (!isFirst) { stream << ','; }
            isFirst = false;
            stream << "{\"name\":\"TfError\",";
            stream << "\"identifier\":\"swiftUsd:ValidationBridge.TfError\",";
            stream << "\"severity\":\"error\",";
            stream << "\"message\":";
            _AppendJSONString(stream, iterator->GetCommentary());
            stream << ",\"validatorName\":\"swiftUsd:ValidationBridge\",";
            stream << "\"sites\":[]}";
        }
        stream << ']';
        return stream.str();
    }
#endif
}

namespace SwiftUsdShellCxx {

std::string SdfPathName(const pxr::SdfPath &path) {
    return path.GetName();
}

std::string SdfPayloadAssetPath(const pxr::SdfPayload &payload) {
    return payload.GetAssetPath();
}

bool SdrShaderInputSdfType(
    const pxr::TfToken &shaderIdentifier,
    const pxr::TfToken &inputName,
    pxr::SdfValueTypeName *result
) {
    if (!result) {
        return false;
    }
    const auto node =
        pxr::SdrRegistry::GetInstance().GetShaderNodeByIdentifier(shaderIdentifier);
    if (!node) {
        return false;
    }
    const auto property = node->GetShaderInput(inputName);
    if (!property) {
        return false;
    }
    *result = property->GetTypeAsSdfType().GetSdfType();
    return true;
}

std::string BindingInfoJSON(
    const pxr::UsdStageRefPtr &stage,
    const std::string &primPath
) {
    try {
        if (!stage) {
            return _ErrorJSON("UsdStage pointer was null.");
        }
        pxr::UsdPrim prim = stage->GetPrimAtPath(pxr::SdfPath(primPath));
        if (!prim.IsValid()) {
            return _ErrorJSON("UsdPrim was invalid.");
        }

        const std::string selectedPath = prim.GetPath().GetAsString();
        const std::string primTypeName = prim.GetTypeName().GetString();

        std::ostringstream stream;
        stream << "{\"ok\":true,";
        _AppendJSONField(stream, "selectedPrimPath", selectedPath);

        if (primTypeName == "Material") {
            stream << ',';
            _AppendJSONField(stream, "effectiveMaterialPath", selectedPath);
            stream << ',';
            _AppendJSONField(stream, "authoredMaterialPath", selectedPath);
            stream << ',';
            _AppendJSONField(stream, "bindingSourcePrimPath", selectedPath);
            stream << ',';
            _AppendJSONField(stream, "bindingStrength", "");
            stream << '}';
            return stream.str();
        }

        std::string effectiveMaterialPath;
        pxr::UsdShadeMaterialBindingAPI bindingAPI(prim);
        pxr::UsdShadeMaterial material = bindingAPI.ComputeBoundMaterial();
        if (material.GetPrim().IsValid()) {
            effectiveMaterialPath = material.GetPath().GetAsString();
        }

        std::string authoredMaterialPath;
        std::string bindingSourcePrimPath;
        std::string bindingStrength;
        pxr::UsdPrim currentPrim = prim;
        while (currentPrim.IsValid()) {
            pxr::UsdShadeMaterialBindingAPI currentBindingAPI(currentPrim);
            pxr::UsdRelationship directRel = currentBindingAPI.GetDirectBindingRel(pxr::TfToken());
            const std::string targetPath = _FirstTargetPath(directRel);
            if (!targetPath.empty()) {
                authoredMaterialPath = targetPath;
                bindingSourcePrimPath = currentPrim.GetPath().GetAsString();
                bindingStrength = _BindingStrength(directRel);
                break;
            }
            currentPrim = currentPrim.GetParent();
        }

        stream << ',';
        _AppendJSONField(stream, "effectiveMaterialPath", effectiveMaterialPath);
        stream << ',';
        _AppendJSONField(stream, "authoredMaterialPath", authoredMaterialPath);
        stream << ',';
        _AppendJSONField(stream, "bindingSourcePrimPath", bindingSourcePrimPath);
        stream << ',';
        _AppendJSONField(stream, "bindingStrength", bindingStrength);
        stream << '}';
        return stream.str();
    } catch (const std::exception &exception) {
        return _ErrorJSON(exception.what());
    } catch (...) {
        return _ErrorJSON("UsdShade material binding query threw an unknown C++ exception.");
    }
}

bool IsValidationRegistryAvailable() {
#if SWIFTUSDSHELL_HAS_USDVALIDATION_REGISTRY
    return true;
#else
    return false;
#endif
}

std::string ValidateStageJSON(
    const pxr::UsdStageRefPtr &stage,
    const std::vector<std::string> &keywords
) {
#if SWIFTUSDSHELL_HAS_USDVALIDATION_REGISTRY
    if (!stage) {
        return _SerializeBridgeIssue("UsdStage pointer was null.");
    }
    try {
        pxr::TfErrorMark errorMark;
        _EnsureValidationRegistryLoaded();
        pxr::UsdValidationContext context(_ToTfTokenVector(keywords));
        return _SerializeErrors(context.Validate(stage), errorMark);
    } catch (const std::exception &exception) {
        return _SerializeBridgeIssue(exception.what());
    } catch (...) {
        return _SerializeBridgeIssue("OpenUSD stage validation threw an unknown C++ exception.");
    }
#else
    return _SerializeBridgeIssue(
        "UsdValidationRegistry execution is unavailable in this SwiftUsd build."
    );
#endif
}

} // namespace SwiftUsdShellCxx
