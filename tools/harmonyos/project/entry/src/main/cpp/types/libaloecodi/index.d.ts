export const back: () => boolean;
export const configure: (archiveFd: number, archiveOffset: number, archiveLength: number,
                         filesPath: string) => boolean;
export const mouseWheel: (x: number, y: number, delta: number) => boolean;
export const nativeVersion: () => string;
export const openUri: (uri: string) => boolean;
export const setDownloadDirectory: (path: string) => boolean;
