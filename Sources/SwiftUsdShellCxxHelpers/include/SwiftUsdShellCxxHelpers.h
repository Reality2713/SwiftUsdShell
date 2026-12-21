#ifndef SWIFTUSDSHELL_CXX_HELPERS_H
#define SWIFTUSDSHELL_CXX_HELPERS_H

#include <string>
#include <vector>
#include "pxr/pxr.h"
#include "pxr/base/tf/token.h"
#include "pxr/usd/sdf/path.h"
#include "pxr/usd/sdf/payload.h"
#include "pxr/usd/sdf/valueTypeName.h"
#include "pxr/usd/usd/stage.h"

namespace SwiftUsdShellCxx {
    std::string SdfPathName(const pxr::SdfPath &path);

    std::string SdfPayloadAssetPath(const pxr::SdfPayload &payload);

    bool SdrShaderInputSdfType(
        const pxr::TfToken &shaderIdentifier,
        const pxr::TfToken &inputName,
        pxr::SdfValueTypeName *result
    );

    std::string BindingInfoJSON(
        const pxr::UsdStageRefPtr &stage,
        const std::string &primPath
    );

    bool IsValidationRegistryAvailable();

    std::string ValidateStageJSON(
        const pxr::UsdStageRefPtr &stage,
        const std::vector<std::string> &keywords
    );
}

#endif /* SWIFTUSDSHELL_CXX_HELPERS_H */
