#pragma once

struct Hit {
    enum Kind : uint8_t {
        None,
        DragBar,
        TabHome,
        TabServers,
        TabSettings,
        Minimize,
        Close,
        MenuClose,
        Accounts,
        AccountsSelect,
        AccountsRemove,
        AccountsAddMs,
        ModalClose,
        ModalCopyCode,
        ModalRetry,
        ModalOpenLink,
        LaunchMain,
        LaunchArrow,
        VersionItem,
        QuickServer,
        OpenReport,
        SrvAdd,
        SrvRefresh,
        SrvVersion,
        SrvRow,
        SrvPlay,
        SrvEdit,
        SrvDelete,
        SrvSave,
        SrvCancel,
        Field,
        SetAdvanced,
        SetSub,
        SetPrealloc,
        SetRamSlider,
        SetFullscreen,
        SetPresetsBtn,
        SetPresetItem,
        SetIntelFlag,
        SetGameErr,
        SetGameCrash,
        SetOnLaunch,
        SetOnClose,
        SetDiscord,
        SetAnimations,
        SetGameDir,
        SetDownloadsDir,
        SetStartup,
        SetDeepBehavior,
        SetDeepVersion,
        SetJreDir,
        ResetCfg,
        ResetGameCfg,
        ResetAssets,
        ResetDownloads,
        ResetJre,
        ResetLauncherCfg,
        ResetGameDir,
        ResetSettings,
        ResetEverything,
        AboutCopy,
        AboutLink,
        ToastClose,
    };

    constexpr Hit(Kind k = None, size_t i = 0) : kind(k), index(i) {}
    bool operator==(const Hit&) const = default;

    Kind kind;
    size_t index;
};

enum FolderPart : size_t {
    FOLDER_OPEN,
    FOLDER_RESET,
    FOLDER_CHANGE,
};

enum AboutLinkId : size_t {
    LINK_DISCORD,
    LINK_GITHUB,
    LINK_DOCS,
    LINK_FAQ,
    LINK_SUPPORT,
    LINK_LATEST_LOG,
    LINK_LOG_FOLDER,
};