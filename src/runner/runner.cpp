#include "./runner.h"

#include "../const/define.h"
#include "../tasks/tasks.h"
#include "../utils/log.h"
#include "./bytecode/BytecodeService.h"
#include "./bytecode/ScriptProtocol.h"

void onScriptComplete(uint8_t slot, uint8_t id) {
#if VUESP_LOG_LEVEL >= 2
  VUESP_LOG(2, "Script %u completed in slot %u\r\n", (unsigned)id, (unsigned)slot);
#else
  (void)slot;
#endif

  scriptProtocol.sendState(id);
}

void setupRunner() {
  bytecodeService.vm().setLogProvider(sendLog);
  bytecodeService.vm().setCompleteCallback(onScriptComplete);
}
