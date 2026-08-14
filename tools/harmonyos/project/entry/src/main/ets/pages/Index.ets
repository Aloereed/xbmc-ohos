import { common } from '@kit.AbilityKit';
import aloecodi from 'libaloecodi.so';
import { fileIo as fs, fileUri, picker } from '@kit.CoreFileKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import mdns from '@ohos.net.mdns';
import { webview } from '@kit.ArkWeb';

const DOMAIN = 0x4b4f4449;
const TAG = 'AloeCodiPrivacy';
// Bump this when the embedded privacy policy content changes so users are asked again.
const PRIVACY_POLICY_VERSION = '20260810';
const PRIVACY_CONSENT_FILE = 'aloecodi-privacy-accepted.txt';

@Entry
@Component
struct Index {
  @State nativeStatus: string = aloecodi.nativeVersion();
  @State runtimeReady: boolean = false;
  @State runtimeError: string = '';
  @State privacyChecked: boolean = false;
  @State showPrivacyDialog: boolean = false;
  private downloadRequestPending: boolean = false;
  private privacyWebController: webview.WebviewController = new webview.WebviewController();
  private videoSurfaceController: XComponentController = new XComponentController();
  private mdnsDiscoveries: Map<string, mdns.DiscoveryService> = new Map();
  private mdnsResolving: Set<string> = new Set();
  private mdnsLost: Set<string> = new Set();

  aboutToAppear(): void {
    this.ensurePrivacyConsent();
  }

  aboutToDisappear(): void {
    this.stopMdnsDiscovery();
  }

  onBackPress(): boolean {
    if (this.showPrivacyDialog) {
      return true;
    }
    return this.runtimeReady && aloecodi.back();
  }

  private consentPath(): string {
    const context = this.hostContext();
    return context !== undefined ? `${context.filesDir}/${PRIVACY_CONSENT_FILE}` : '';
  }

  private hostContext(): common.UIAbilityContext | undefined {
    try {
      const context = this.getUIContext().getHostContext();
      if (context !== undefined) {
        return context as common.UIAbilityContext;
      }
    } catch (_error) {
      // Fall through to getContext for the first frame.
    }
    try {
      return getContext(this) as common.UIAbilityContext;
    } catch (_error) {
      return undefined;
    }
  }

  private ensurePrivacyConsent(): void {
    const path = this.consentPath();
    if (path.length === 0) {
      // Context is not ready yet; retry on the next frame.
      setTimeout((): void => {
        this.ensurePrivacyConsent();
      }, 50);
      return;
    }

    try {
      if (fs.accessSync(path)) {
        const accepted = fs.readTextSync(path).trim();
        if (accepted === PRIVACY_POLICY_VERSION) {
          hilog.info(DOMAIN, TAG, 'Privacy policy already accepted version=%{public}s',
            PRIVACY_POLICY_VERSION);
          this.privacyChecked = true;
          this.showPrivacyDialog = false;
          this.prepareRuntime();
          return;
        }
      }
    } catch (error) {
      hilog.warn(DOMAIN, TAG, 'Failed to read privacy consent: %{public}s', JSON.stringify(error));
    }

    hilog.info(DOMAIN, TAG, 'Showing privacy policy version=%{public}s', PRIVACY_POLICY_VERSION);
    this.privacyChecked = true;
    this.showPrivacyDialog = true;
  }

  private persistPrivacyConsent(): boolean {
    const path = this.consentPath();
    if (path.length === 0) {
      return false;
    }
    try {
      const pathFile = fs.openSync(path,
        fs.OpenMode.READ_WRITE | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
      fs.writeSync(pathFile.fd, PRIVACY_POLICY_VERSION);
      fs.closeSync(pathFile);
      hilog.info(DOMAIN, TAG, 'Privacy policy accepted path=%{public}s', path);
      return true;
    } catch (error) {
      hilog.error(DOMAIN, TAG, 'Failed to persist privacy consent: %{public}s',
        JSON.stringify(error));
      return false;
    }
  }

  private onPrivacyAccepted(): void {
    if (!this.persistPrivacyConsent()) {
      this.runtimeError = '无法保存隐私政策同意状态';
      return;
    }
    this.showPrivacyDialog = false;
    this.prepareRuntime();
  }

  private onPrivacyDeclined(): void {
    hilog.info(DOMAIN, TAG, 'Privacy policy declined; terminating');
    const context = this.hostContext();
    if (context !== undefined) {
      context.terminateSelf().catch((error: Error) => {
        hilog.error(DOMAIN, TAG, 'terminateSelf failed: %{public}s', JSON.stringify(error));
      });
    }
  }

  private async prepareRuntime(): Promise<void> {
    const context = this.hostContext();
    if (context === undefined) {
      this.runtimeError = 'AloeCodi runtime error: missing UIAbilityContext';
      return;
    }
    try {
      const archive = await context.resourceManager.getRawFd('aloecodi-runtime.tar');
      const configured = aloecodi.configure(archive.fd, archive.offset, archive.length,
        context.filesDir);
      await context.resourceManager.closeRawFd('aloecodi-runtime.tar');
      if (configured) {
        const bridgePath = `${context.filesDir}/aloecodi-download-path.txt`;
        let storedDownloadPath = '';
        try {
          if (fs.accessSync(bridgePath)) {
            storedDownloadPath = fs.readTextSync(bridgePath).trim();
            if (storedDownloadPath.length > 0 && fs.accessSync(storedDownloadPath)) {
              aloecodi.setDownloadDirectory(storedDownloadPath);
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
        this.startMdnsDiscovery(context);
        this.runtimeReady = true;
      } else {
        this.runtimeError = 'AloeCodi runtime extraction failed';
      }
    } catch (error) {
      this.runtimeError = `AloeCodi runtime error: ${error}`;
    }
  }

  private startMdnsDiscovery(context: common.UIAbilityContext): void {
    if (this.mdnsDiscoveries.size > 0) {
      return;
    }

    const serviceTypes: Array<string> =
      ['_webdav._tcp', '_webdavs._tcp', '_smb._tcp', '_ftp._tcp'];
    serviceTypes.forEach((serviceType: string): void => {
      try {
        const discovery = mdns.createDiscoveryService(context, serviceType);
        discovery.on('serviceFound', (serviceInfo: mdns.LocalServiceInfo): void => {
          const foundType = serviceInfo.serviceType.length > 0 ?
            serviceInfo.serviceType : serviceType;
          this.mdnsLost.delete(`${serviceInfo.serviceName}\n${foundType}`);
          this.resolveMdnsService(context, serviceInfo, serviceType);
        });
        discovery.on('serviceLost', (serviceInfo: mdns.LocalServiceInfo): void => {
          const resolvedType = serviceInfo.serviceType.length > 0 ?
            serviceInfo.serviceType : serviceType;
          this.mdnsLost.add(`${serviceInfo.serviceName}\n${resolvedType}`);
          aloecodi.mdnsServiceRemove(serviceInfo.serviceName, resolvedType);
          hilog.info(DOMAIN, TAG, 'mDNS service lost: %{public}s %{public}s',
            serviceInfo.serviceName, resolvedType);
        });
        discovery.startSearchingMDNS();
        this.mdnsDiscoveries.set(serviceType, discovery);
        hilog.info(DOMAIN, TAG, 'Started mDNS discovery: %{public}s', serviceType);
      } catch (error) {
        hilog.error(DOMAIN, TAG, 'Failed to start mDNS discovery %{public}s: %{public}s',
          serviceType, JSON.stringify(error));
      }
    });
  }

  private stopMdnsDiscovery(): void {
    this.mdnsDiscoveries.forEach((discovery: mdns.DiscoveryService,
      serviceType: string): void => {
      try {
        discovery.stopSearchingMDNS();
        discovery.off('serviceFound');
        discovery.off('serviceLost');
      } catch (error) {
        hilog.warn(DOMAIN, TAG, 'Failed to stop mDNS discovery %{public}s: %{public}s',
          serviceType, JSON.stringify(error));
      }
    });
    this.mdnsDiscoveries.clear();
    this.mdnsResolving.clear();
    this.mdnsLost.clear();
  }

  private async resolveMdnsService(context: common.UIAbilityContext,
    serviceInfo: mdns.LocalServiceInfo, fallbackType: string): Promise<void> {
    const serviceType = serviceInfo.serviceType.length > 0 ?
      serviceInfo.serviceType : fallbackType;
    const key = `${serviceInfo.serviceName}\n${serviceType}`;
    if (this.mdnsResolving.has(key)) {
      return;
    }
    this.mdnsResolving.add(key);
    try {
      const resolved = await mdns.resolveLocalService(context, serviceInfo);
      const address = resolved.host?.address ?? '';
      const port = resolved.port ?? 0;
      if (address.length === 0 || port <= 0) {
        hilog.warn(DOMAIN, TAG, 'mDNS resolve returned no endpoint: %{public}s %{public}s',
          resolved.serviceName, serviceType);
        return;
      }
      if (this.mdnsLost.has(key)) {
        return;
      }
      aloecodi.mdnsServiceUpsert(resolved.serviceName, serviceType, address, port,
        resolved.serviceAttribute ?? []);
      hilog.info(DOMAIN, TAG, 'Resolved mDNS service: %{public}s %{public}s %{public}s:%{public}d',
        resolved.serviceName, serviceType, address, port);
    } catch (error) {
      hilog.warn(DOMAIN, TAG, 'Failed to resolve mDNS service %{public}s %{public}s: %{public}s',
        serviceInfo.serviceName, serviceType, JSON.stringify(error));
    } finally {
      this.mdnsResolving.delete(key);
    }
  }

  private async requestDownloadDirectory(bridgePath: string): Promise<void> {
    if (this.downloadRequestPending) {
      return;
    }

    this.downloadRequestPending = true;
    try {
      const context = this.hostContext();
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
      aloecodi.setDownloadDirectory(downloadPath);
      hilog.info(DOMAIN, TAG, 'Authorized Downloads path: %{public}s', downloadPath);
    } catch (error) {
      // A cancelled picker is intentionally retried on the next launch.
      hilog.warn(DOMAIN, TAG, 'Downloads request failed or was cancelled: %{public}s',
        JSON.stringify(error));
    } finally {
      this.downloadRequestPending = false;
    }
  }

  @Builder
  PrivacyDialog() {
    Column() {
      Text($r('app.string.privacy_title'))
        .fontSize(22)
        .fontWeight(FontWeight.Bold)
        .fontColor('#111827')
        .margin({ top: 20, bottom: 8 })

      Text($r('app.string.privacy_intro'))
        .fontSize(14)
        .fontColor('#4B5563')
        .textAlign(TextAlign.Center)
        .padding({ left: 20, right: 20 })
        .margin({ bottom: 12 })

      Web({
        src: $rawfile('privacy-statement.html'),
        controller: this.privacyWebController
      })
        .width('100%')
        .layoutWeight(1)
        .javaScriptAccess(false)
        .domStorageAccess(false)
        .fileAccess(true)
        .imageAccess(true)
        .backgroundColor('#FFFFFF')
        .border({ width: 1, color: '#E5E7EB', radius: 8 })
        .margin({ left: 16, right: 16 })

      Row({ space: 12 }) {
        Button($r('app.string.privacy_decline'))
          .layoutWeight(1)
          .height(44)
          .fontSize(16)
          .fontColor('#111827')
          .backgroundColor('#E5E7EB')
          .onClick((): void => {
            this.onPrivacyDeclined();
          })

        Button($r('app.string.privacy_accept'))
          .layoutWeight(1)
          .height(44)
          .fontSize(16)
          .fontColor('#FFFFFF')
          .backgroundColor('#16A34A')
          .onClick((): void => {
            this.onPrivacyAccepted();
          })
      }
      .width('100%')
      .padding({ left: 16, right: 16, top: 16, bottom: 20 })
    }
    .width('92%')
    .height('86%')
    .constraintSize({ maxWidth: 720, maxHeight: 900 })
    .backgroundColor('#FFFFFF')
    .borderRadius(16)
    .shadow({ radius: 24, color: '#66000000', offsetX: 0, offsetY: 8 })
  }

  build() {
    Stack({ alignContent: Alignment.Center }) {
      if (this.runtimeReady) {
        XComponent({
          id: 'AloeCodiVideoSurface',
          type: XComponentType.SURFACE,
          controller: this.videoSurfaceController
        })
          .width('100%')
          .height('100%')
          .backgroundColor(Color.Black)
          .onLoad((): void => {
            const surfaceId = this.videoSurfaceController.getXComponentSurfaceId();
            aloecodi.setVideoSurface(surfaceId);
          })
          .onDestroy((): void => {
            aloecodi.clearVideoSurface();
          })

        XComponent({
          id: 'AloeCodiRenderSurface',
          type: XComponentType.SURFACE,
          libraryname: 'aloecodi'
        })
          .width('100%')
          .height('100%')
          .backgroundColor(Color.Transparent)
          .focusable(true)
          .focusOnTouch(true)
          .defaultFocus(true)
          .onAxisEvent((event: AxisEvent): void => {
            if (event.action === AxisAction.UPDATE) {
              const uiContext = this.getUIContext();
              aloecodi.mouseWheel(uiContext.vp2px(event.x), uiContext.vp2px(event.y),
                event.getVerticalAxisValue());
            }
          })
      } else if (!this.showPrivacyDialog) {
        Text(this.runtimeError.length > 0 ? this.runtimeError :
          (this.privacyChecked ? 'Preparing AloeCodi runtime...' : 'Starting AloeCodi...'))
          .fontColor('#FFFFFF')
          .fontSize(18)
      }

      if (this.showPrivacyDialog) {
        Column() {
          this.PrivacyDialog()
        }
        .width('100%')
        .height('100%')
        .justifyContent(FlexAlign.Center)
        .backgroundColor('#CC000000')
      }
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#000000')
  }
}
