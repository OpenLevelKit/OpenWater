#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"

class FOpenWaterModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("OpenWater"));
        AddShaderSourceDirectoryMapping(TEXT("/Plugin/OpenWater"), Plugin->GetBaseDir() / TEXT("Shaders"));
    }
};

IMPLEMENT_MODULE(FOpenWaterModule, OpenWater)
