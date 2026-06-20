#pragma once

#include "cConfig.hpp"
#include <string>
#include <direct.h>
#include "loader.hpp"
#include "log.h"

#define CONFIG_FILE_NAME       "d2ext.ini"

class CfgLoad
{
public:
    CfgLoad(const char * iniFile = CONFIG_FILE_NAME)
    {
        char path[512];

        getAbsoluteName(iniFile, path, sizeof(path));
        log_trace("config file %s\n", path);
        std::string fileName(path);
        mConfig.setFileName(path);
    }

    static Config::Section      section(const char * sectionName)
    {
        return config().section(sectionName);
    }

    static const Config&        config()
    {
        return inst().mConfig;
    }

private:
    static const CfgLoad &      inst()
    {
        static CfgLoad gCfgLoad;
        return gCfgLoad;
    }

private:
    std::string         mFileName;
    Config              mConfig;
};
