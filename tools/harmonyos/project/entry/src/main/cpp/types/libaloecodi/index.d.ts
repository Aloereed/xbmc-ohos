export const back: () => boolean;
export const configure: (archiveFd: number, archiveOffset: number, archiveLength: number,
                         filesPath: string) => boolean;
export const mouseWheel: (x: number, y: number, delta: number) => boolean;
export const mdnsServiceRemove: (name: string, type: string) => boolean;
export const mdnsServiceUpsert: (name: string, type: string, address: string, port: number,
                                 attributes: Array<{ key: string, value: Array<number> }>) => boolean;
export const nativeVersion: () => string;
export const openUri: (uri: string) => boolean;
export const setDownloadDirectory: (path: string) => boolean;
export const setVideoSurface: (surfaceId: string) => boolean;
export const clearVideoSurface: () => void;
