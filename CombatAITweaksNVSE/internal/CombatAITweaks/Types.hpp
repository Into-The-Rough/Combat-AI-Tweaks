#pragma once

#include <windows.h>

typedef unsigned int UInt32;
typedef int SInt32;
typedef unsigned char UInt8;
typedef UInt32 PluginHandle;

struct PluginInfo {
    enum { kInfoVersion = 1 };
    UInt32 infoVersion;
    const char* name;
    UInt32 version;
};

struct NVSEInterface {
    UInt32 nvseVersion;
    UInt32 runtimeVersion;
    UInt32 editorVersion;
    UInt32 isEditor;
    bool (*RegisterCommand)(void* info);
    void (*SetOpcodeBase)(UInt32 opcode);
    void* (*QueryInterface)(UInt32 id);
    PluginHandle (*GetPluginHandle)();
};

enum { kInterface_Messaging = 2 };

struct NVSEMessagingInterface {
    struct Message {
        const char* sender;
        UInt32 type;
        UInt32 dataLen;
        void* data;
    };
    typedef void (*EventCallback)(Message* msg);
    enum {
        kMessage_PostLoadGame = 8,
        kMessage_NewGame = 14,
        kMessage_ReloadConfig = 25
    };
    UInt32 version;
    bool (*RegisterListener)(PluginHandle listener, const char* sender, EventCallback handler);
    bool (*Dispatch)(PluginHandle sender, UInt32 messageType, void* data, UInt32 dataLen, const char* receiver);
};
