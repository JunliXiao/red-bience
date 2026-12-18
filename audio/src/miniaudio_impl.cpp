// miniaudio 的實作只在這個檔案編譯一次。只用到播放裝置，其餘功能關掉以縮短編譯時間與縮小執行檔。
// 以 -isystem 引入標頭時，第三方的警告會被自動略過。
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"
