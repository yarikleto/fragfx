#include "../hevc.h"

namespace platform {

const char *HevcOptions() { return "-c:v hevc_videotoolbox -q:v 65 -pix_fmt p010le -tag:v hvc1"; }

}
