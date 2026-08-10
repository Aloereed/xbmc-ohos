import kodi from 'libkodi.so';
import { fileIo as fs, fileUri, picker } from '@kit.CoreFileKit';
import { hilog } from '@kit.PerformanceAnalysisKit';

const DOMAIN = 0x4b4f4449;
const TAG = 'KodiDownloads';

@Entry
@Component
struct Index {
  @State nativeStatus: string = kodi.nativeVersion();
  @State runtimeReady: boolean = false;
  @State runtimeError: string = '';
  private downloadRequestPending: boolean = false;

  aboutToAppear(): void {
    this.prepareRuntime();
  }

  private async prepareRuntime(): Promise<void> {
    const context = getContext(this);
    try {
      const archive = await context.resourceManager.getRawFd('kodi-runtime.tar');
      const configured = kodi.configure(archive.fd, archive.offset, archive.length, context.filesDir);
      await context.resourceManager.closeRawFd('kodi-runtime.tar');
      if (configured) {
        const bridgePath = `${context.filesDir}/kodi-download-path.txt`;
        let storedDownloadPath = '';
        try {
          if (fs.accessSync(bridgePath)) {
            storedDownloadPath = fs.readTextSync(bridgePath).trim();
            if (storedDownloadPath.length > 0 && fs.accessSync(storedDownloadPath)) {
              kodi.setDownloadDirectory(storedDownloadPath);
              hilog.info(DOMAIN, TAG, 'Reusing authorized Downloads path: %{public}s',
                storedDownloadPath);
            } else {
              storedDownloadPath = '';
            }
          }
        } catch (error) {
          storedDownloadPath = '';
        }
        if (storedDownloadPath.length === 0) {
          await new Promise<void>((resolve: () => void): void => {
            setTimeout(resolve, 300);
          });
          await this.requestDownloadDirectory(bridgePath);
        }
        this.runtimeReady = true;
      } else {
        this.runtimeError = 'Kodi runtime extraction failed';
      }
    } catch (error) {
      this.runtimeError = `Kodi runtime error: ${error}`;
    }
  }

  private async requestDownloadDirectory(bridgePath: string): Promise<void> {
    if (this.downloadRequestPending) {
      return;
    }

    this.downloadRequestPending = true;
    try {
      const context = this.getUIContext().getHostContext();
      if (context === undefined) {
        return;
      }

      const documentPicker = new picker.DocumentViewPicker(context);
      const options = new picker.DocumentSaveOptions();
      options.pickerMode = picker.DocumentPickerMode.DOWNLOAD;
      hilog.info(DOMAIN, TAG, 'Requesting app-specific Downloads directory');
      const uris = await documentPicker.save(options);
      if (uris.length === 0) {
        hilog.warn(DOMAIN, TAG, 'Downloads picker returned no URI');
        return;
      }

      const downloadPath = new fileUri.FileUri(uris[0]).path;
      if (downloadPath.length === 0) {
        hilog.error(DOMAIN, TAG, 'Downloads picker URI converted to an empty path');
        return;
      }

      const pathFile = fs.openSync(bridgePath,
        fs.OpenMode.READ_WRITE | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
      fs.writeSync(pathFile.fd, downloadPath);
      fs.closeSync(pathFile);
      kodi.setDownloadDirectory(downloadPath);
      hilog.info(DOMAIN, TAG, 'Authorized Downloads path: %{public}s', downloadPath);
    } catch (error) {
      // A cancelled picker is intentionally retried on the next launch.
      hilog.warn(DOMAIN, TAG, 'Downloads request failed or was cancelled: %{public}s',
        JSON.stringify(error));
    } finally {
      this.downloadRequestPending = false;
    }
  }

  build() {
    Stack({ alignContent: Alignment.Bottom }) {
      if (this.runtimeReady) {
        XComponent({
          id: 'KodiRenderSurface',
          type: XComponentType.SURFACE,
          libraryname: 'kodi'
        })
          .width('100%')
          .height('100%')
          .focusable(true)
          .focusOnTouch(true)
          .defaultFocus(true)
          .onAxisEvent((event: AxisEvent): void => {
            if (event.action === AxisAction.UPDATE) {
              const uiContext = this.getUIContext();
              kodi.mouseWheel(uiContext.vp2px(event.x), uiContext.vp2px(event.y),
                event.getVerticalAxisValue());
            }
          })
      } else {
        Text(this.runtimeError.length > 0 ? this.runtimeError : 'Preparing Kodi runtime...')
          .fontColor('#FFFFFF')
          .fontSize(18)
      }

    }
    .width('100%')
    .height('100%')
    .backgroundColor('#000000')
  }
}
