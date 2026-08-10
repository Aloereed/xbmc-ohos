import { AbilityConstant, UIAbility, Want } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { window } from '@kit.ArkUI';
import aloecodi from 'libaloecodi.so';

const DOMAIN = 0x4b4f4449;
const TAG = 'AloeCodi';

export default class EntryAbility extends UIAbility {
  private openAssociatedFile(want: Want): void {
    if (want.uri && !aloecodi.openUri(want.uri)) {
      hilog.warn(DOMAIN, TAG, 'Rejected associated file URI');
    }
  }

  onCreate(want: Want, launchParam: AbilityConstant.LaunchParam): void {
    hilog.info(DOMAIN, TAG, 'AloeCodi HarmonyOS ability created');
    this.openAssociatedFile(want);
  }

  onNewWant(want: Want, launchParam: AbilityConstant.LaunchParam): void {
    hilog.info(DOMAIN, TAG, 'AloeCodi received a new file association Want');
    this.openAssociatedFile(want);
  }

  onWindowStageCreate(windowStage: window.WindowStage): void {
    windowStage.loadContent('pages/Index', (error) => {
      if (error.code) {
        hilog.error(DOMAIN, TAG, 'Failed to load AloeCodi page: %{public}s', JSON.stringify(error));
      }
    });
  }
}
