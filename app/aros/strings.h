/* strings.h - made by tools/catcomp.py from app/aros/catalogs/OpenCode.cd; do not edit. */
#ifndef OC_STRINGS_H
#define OC_STRINGS_H

#define MSG_ALL_PROJECTS 1
#define MSG_WHOLE_PROJECT 2
#define MSG_SEARCH 3
#define MSG_FOLDER 4
#define MSG_NEW_SESSION_BTN 5
#define MSG_CHANGES_BTN 6
#define MSG_FILES_BTN 7
#define MSG_STATUS_BTN 8
#define MSG_ONCE 9
#define MSG_ALWAYS 10
#define MSG_REJECT 11
#define MSG_ASK_TITLE 12
#define MSG_PROMPT 13
#define MSG_SEND 14
#define MSG_ABORT 15
#define MSG_AGENT 16
#define MSG_MODEL 17
#define MSG_DEFAULT_AGENT 18
#define MSG_DEFAULT_MODEL 19
#define MSG_DEFAULT_FMT 20
#define MSG_HISTORY 21
#define MSG_FULL_OUTPUT 22
#define MSG_CLOSE_TAB_BTN 23
#define MSG_WELCOME 24
#define MSG_LOADING 25
#define MSG_ALLOW_FMT 26
#define MSG_ALLOW_MORE_FMT 27
#define MSG_FOLDER_HINT 28
#define MSG_NO_FILES 29
#define MSG_MENU_PROJECT 30
#define MSG_MENU_NEW 31
#define MSG_MENU_CHANGES 32
#define MSG_MENU_FILES 33
#define MSG_MENU_STATUS 34
#define MSG_MENU_QUIT 35
#define MSG_MENU_EDIT 36
#define MSG_MENU_COPYT 37
#define MSG_MENU_COPYR 38
#define MSG_MENU_SESSION 39
#define MSG_MENU_ABORT 40
#define MSG_MENU_FIND 41
#define MSG_MENU_NEXTTAB 42
#define MSG_MENU_PREVTAB 43
#define MSG_MENU_CLOSETAB 44
#define MSG_COPY_FAILED 45
#define MSG_REPLY_COPIED 46
#define MSG_TRANSCRIPT_COPIED 47
#define MSG_DIFF_TITLE 48
#define MSG_LAST_TURN 49
#define MSG_WORKING_COPY 50
#define MSG_SIDE_BY_SIDE 51
#define MSG_REVERT_TURN 52
#define MSG_UNDO_REVERT 53
#define MSG_KEEP_REVERT 54
#define MSG_CLOSE 55
#define MSG_REVERTED_FMT 56
#define MSG_FILES_FMT 57
#define MSG_FILES_TITLE 58
#define MSG_UP 59
#define MSG_FIND 60
#define MSG_TOP 61
#define MSG_SEARCH_RESULTS 62
#define MSG_BINARY_FMT 63
#define MSG_STATUS_TITLE 64
#define MSG_PAGE_OVERVIEW 65
#define MSG_PAGE_PROVIDERS 66
#define MSG_PAGE_PLUGINS 67
#define MSG_PAGE_WORKTREES 68
#define MSG_MCP_SERVERS 69
#define MSG_CONNECT_BTN 70
#define MSG_DISCONNECT 71
#define MSG_CHANGED_FILES 72
#define MSG_PROVIDERS 73
#define MSG_PLUGINS 74
#define MSG_REFRESH 75
#define MSG_NO_MCP 76
#define MSG_NO_CHANGES 77
#define MSG_NO_PROVIDERS 78
#define MSG_NO_PLUGINS 79
#define MSG_ERROR_FMT 80
#define MSG_USAGE_WAIT 81
#define MSG_KEYS 82
#define MSG_SET_KEY 83
#define MSG_REMOVE_KEY 84
#define MSG_CHECK_UPDATES 85
#define MSG_UPDATE_PLUGIN 86
#define MSG_WORKTREES 87
#define MSG_WT_NAME 88
#define MSG_WT_CREATE 89
#define MSG_WT_REMOVE 90
#define MSG_WT_OPEN 91
#define MSG_NO_WORKTREES 92
#define MSG_NO_KEY_METHOD 93
#define MSG_NO_KEY_STORED 94
#define MSG_KEY_TITLE 95
#define MSG_KEY_FOR_FMT 96
#define MSG_KEY 97
#define MSG_KEY_LABEL 98
#define MSG_SAVE 99
#define MSG_CANCEL 100
#define MSG_KEY_NOTE 101
#define MSG_CONNECT_TITLE 102
#define MSG_SAVED 103
#define MSG_SERVER 104
#define MSG_PASSWORD 105
#define MSG_PAIR_CODE 106
#define MSG_REMEMBER 107
#define MSG_CONNECT 108
#define MSG_NONE 109
#define MSG_CANT_START 110
#define MSG_PAIR_FAILED 111
#define MSG_QUESTION 112
#define MSG_SUBMIT 113
#define MSG_OPEN_BROWSER_FMT 114
#define MSG_DROPPED_FMT 115
#define MSG_DROP_TOO_BIG_FMT 116
#define MSG_DROP_FOLDER_FMT 117
#define MSG_DROP_UNREADABLE_FMT 118
#define MSG_ALERT_FINISHED 119
#define MSG_ALERT_PERMISSION 120
#define MSG_ALERT_QUESTION 121
#define MSG_ALERT_FMT 122
#define MSG_UNTITLED 123
#define MSG_CONN_CONNECTED 124
#define MSG_CONN_CONNECTING 125
#define MSG_CONN_RECONNECTING 126
#define MSG_CONN_PASSWORD 127
#define MSG_SENDING 128
#define MSG_MENU_UPDATE 129
#define MSG_UPDATE_TITLE 130
#define MSG_UPDATE_AVAILABLE 131
#define MSG_UPDATE_GET 132
#define MSG_UPDATE_READY 133
#define MSG_UPDATE_RESTART 134
#define MSG_UPDATE_NONE 135
#define MSG_UPDATE_FAILED 136
#define MSG_UPDATE_OK 137
#define MSG_HOST_OLD 138
#define MSG_HOST_NEW 139
#define MSG_UPDATE_HOST 140
#define MSG_WHY_NO_STACK 141
#define MSG_WHY_ADDRESS 142
#define MSG_WHY_NO_HOST 143
#define MSG_WHY_NO_SERVER 144
#define MSG_WHY_PASSWORD 145
#define MSG_WHY_SERVER 146
#define MSG_WHY_NOT_OPENCODE 147

#define OC_STRINGS_COUNT 147

/* the built-in (English) text of each id, in id order */
static const struct { long id; const char *text; } oc_strings[] = {
    { MSG_ALL_PROJECTS, "All projects" },
    { MSG_WHOLE_PROJECT, "Whole project" },
    { MSG_SEARCH, "Search" },
    { MSG_FOLDER, "Folder" },
    { MSG_NEW_SESSION_BTN, "_New session" },
    { MSG_CHANGES_BTN, "_Changes" },
    { MSG_FILES_BTN, "_Files" },
    { MSG_STATUS_BTN, "S_tatus" },
    { MSG_ONCE, "_Once" },
    { MSG_ALWAYS, "Al_ways" },
    { MSG_REJECT, "_Reject" },
    { MSG_ASK_TITLE, "Ask OpenCode" },
    { MSG_PROMPT, "\033bPrompt" },
    { MSG_SEND, "_Send" },
    { MSG_ABORT, "_Abort" },
    { MSG_AGENT, "Agent" },
    { MSG_MODEL, "Model" },
    { MSG_DEFAULT_AGENT, "default agent" },
    { MSG_DEFAULT_MODEL, "default model" },
    { MSG_DEFAULT_FMT, "default: %s" },
    { MSG_HISTORY, "History" },
    { MSG_FULL_OUTPUT, "Full output" },
    { MSG_CLOSE_TAB_BTN, "Close tab" },
    { MSG_WELCOME, "# OpenCode\n\nPick a session on the left, or type a prompt below to start one.\n" },
    { MSG_LOADING, "Loading..." },
    { MSG_ALLOW_FMT, "Allow %s ?" },
    { MSG_ALLOW_MORE_FMT, "Allow %s  (+%u more)" },
    { MSG_FOLDER_HINT, "Folder: give a path below the project, or a full path" },
    { MSG_NO_FILES, "(no files)" },
    { MSG_MENU_PROJECT, "Project" },
    { MSG_MENU_NEW, "New session" },
    { MSG_MENU_CHANGES, "Changes..." },
    { MSG_MENU_FILES, "Files..." },
    { MSG_MENU_STATUS, "Status..." },
    { MSG_MENU_QUIT, "Quit" },
    { MSG_MENU_EDIT, "Edit" },
    { MSG_MENU_COPYT, "Copy transcript" },
    { MSG_MENU_COPYR, "Copy last reply" },
    { MSG_MENU_SESSION, "Session" },
    { MSG_MENU_ABORT, "Abort run" },
    { MSG_MENU_FIND, "Find file (@)..." },
    { MSG_MENU_NEXTTAB, "Next tab" },
    { MSG_MENU_PREVTAB, "Previous tab" },
    { MSG_MENU_CLOSETAB, "Close tab" },
    { MSG_COPY_FAILED, "Copy failed." },
    { MSG_REPLY_COPIED, "Last reply copied." },
    { MSG_TRANSCRIPT_COPIED, "Transcript copied." },
    { MSG_DIFF_TITLE, "OpenCode - changes" },
    { MSG_LAST_TURN, "Last turn" },
    { MSG_WORKING_COPY, "Working copy (git)" },
    { MSG_SIDE_BY_SIDE, "Side by side" },
    { MSG_REVERT_TURN, "_Revert turn" },
    { MSG_UNDO_REVERT, "_Undo revert" },
    { MSG_KEEP_REVERT, "_Keep revert" },
    { MSG_CLOSE, "_Close" },
    { MSG_REVERTED_FMT, "Reverted to before %s: Undo, or Keep to make it final" },
    { MSG_FILES_FMT, "%d file(s)" },
    { MSG_FILES_TITLE, "OpenCode - files" },
    { MSG_UP, "_Up" },
    { MSG_FIND, "Find" },
    { MSG_TOP, "(top)" },
    { MSG_SEARCH_RESULTS, "Search results" },
    { MSG_BINARY_FMT, "(binary file, %lu bytes)" },
    { MSG_STATUS_TITLE, "OpenCode - status" },
    { MSG_PAGE_OVERVIEW, "Overview" },
    { MSG_PAGE_PROVIDERS, "Providers" },
    { MSG_PAGE_PLUGINS, "Plugins" },
    { MSG_PAGE_WORKTREES, "Worktrees" },
    { MSG_MCP_SERVERS, "MCP servers" },
    { MSG_CONNECT_BTN, "C_onnect" },
    { MSG_DISCONNECT, "_Disconnect" },
    { MSG_CHANGED_FILES, "Changed files (double-click: diff)" },
    { MSG_PROVIDERS, "Providers in use" },
    { MSG_PLUGINS, "Plugins" },
    { MSG_REFRESH, "_Refresh" },
    { MSG_NO_MCP, "No MCP servers" },
    { MSG_NO_CHANGES, "No changes" },
    { MSG_NO_PROVIDERS, "No providers" },
    { MSG_NO_PLUGINS, "No plugins" },
    { MSG_ERROR_FMT, "Error: %s" },
    { MSG_USAGE_WAIT, "Usage: ..." },
    { MSG_KEYS, "Provider keys" },
    { MSG_SET_KEY, "Set _key..." },
    { MSG_REMOVE_KEY, "Remo_ve key" },
    { MSG_CHECK_UPDATES, "C_heck for updates" },
    { MSG_UPDATE_PLUGIN, "_Update selected" },
    { MSG_WORKTREES, "Worktrees of this project" },
    { MSG_WT_NAME, "Name" },
    { MSG_WT_CREATE, "Cr_eate" },
    { MSG_WT_REMOVE, "Re_move" },
    { MSG_WT_OPEN, "_Open as folder" },
    { MSG_NO_WORKTREES, "No worktrees" },
    { MSG_NO_KEY_METHOD, "%s does not take a key; connect it on the server." },
    { MSG_NO_KEY_STORED, "No key is stored for %s." },
    { MSG_KEY_TITLE, "OpenCode - provider key" },
    { MSG_KEY_FOR_FMT, "Key for %s" },
    { MSG_KEY, "Key" },
    { MSG_KEY_LABEL, "Label" },
    { MSG_SAVE, "_Save" },
    { MSG_CANCEL, "_Cancel" },
    { MSG_KEY_NOTE, "The key is stored on the server, not on this machine." },
    { MSG_CONNECT_TITLE, "OpenCode - connect" },
    { MSG_SAVED, "Saved" },
    { MSG_SERVER, "Server" },
    { MSG_PASSWORD, "Password" },
    { MSG_PAIR_CODE, "Pair code" },
    { MSG_REMEMBER, "Remember" },
    { MSG_CONNECT, "_Connect" },
    { MSG_NONE, "(none)" },
    { MSG_CANT_START, "Could not start the connection." },
    { MSG_PAIR_FAILED, "Pairing failed." },
    { MSG_QUESTION, "Question" },
    { MSG_SUBMIT, "_Submit" },
    { MSG_OPEN_BROWSER_FMT, "%s (open in a browser)" },
    { MSG_DROPPED_FMT, "Attached %s." },
    { MSG_DROP_TOO_BIG_FMT, "%s is too big to attach (4 MB at most)." },
    { MSG_DROP_FOLDER_FMT, "%s is a folder; drop files." },
    { MSG_DROP_UNREADABLE_FMT, "Could not read %s." },
    { MSG_ALERT_FINISHED, "Finished its run." },
    { MSG_ALERT_PERMISSION, "Asks for a permission." },
    { MSG_ALERT_QUESTION, "Has a question for you." },
    { MSG_ALERT_FMT, "%s: %s" },
    { MSG_UNTITLED, "New session" },
    { MSG_CONN_CONNECTED, "connected" },
    { MSG_CONN_CONNECTING, "connecting" },
    { MSG_CONN_RECONNECTING, "reconnecting" },
    { MSG_CONN_PASSWORD, "wrong password" },
    { MSG_SENDING, ", sending" },
    { MSG_MENU_UPDATE, "Check for updates..." },
    { MSG_UPDATE_TITLE, "OpenCode update" },
    { MSG_UPDATE_AVAILABLE, "OpenCode %s is available (installed: %s).\n\n%s\n\nDownload it now?" },
    { MSG_UPDATE_GET, "_Download|_Later" },
    { MSG_UPDATE_READY, "OpenCode %s is downloaded and checked.\nRestart OpenCode now to install it?\nOtherwise it is installed at the next start." },
    { MSG_UPDATE_RESTART, "_Restart|_Later" },
    { MSG_UPDATE_NONE, "OpenCode %s is up to date (%s channel)." },
    { MSG_UPDATE_FAILED, "No update was installed:\n%s" },
    { MSG_UPDATE_OK, "_OK" },
    { MSG_HOST_OLD, "The OpenCode server runs version %s.\nThis program needs %s or newer.\n\nUpdate OpenCode on the host." },
    { MSG_HOST_NEW, "The OpenCode server runs version %s.\nThis program was made for versions before %s,\nso some parts may not work.\n\nLook for an update with \"Check for updates...\" in the Project menu." },
    { MSG_UPDATE_HOST, "OpenCode %s is available, but it needs\nOpenCode %s or newer on the host, which runs %s.\n\nUpdate OpenCode on the host first." },
    { MSG_WHY_NO_STACK, "The network is not running.\nStart TCP/IP on this machine first." },
    { MSG_WHY_ADDRESS, "This address is not valid. It should look like\nhttp://192.168.1.10:4096" },
    { MSG_WHY_NO_HOST, "No computer with this name was found.\nCheck the server address." },
    { MSG_WHY_NO_SERVER, "No server answers at this address. Check the address\nand that OpenCode is running on the host." },
    { MSG_WHY_PASSWORD, "The server refused the password.\nCheck it, or use a pair code." },
    { MSG_WHY_SERVER, "The server answered with an error.\nLook in its log on the host." },
    { MSG_WHY_NOT_OPENCODE, "Something answers there, but not an OpenCode server.\nCheck the address and the port." },
};

#endif
