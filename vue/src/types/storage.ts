import type { ComputedRef, Ref } from 'vue';
import type { IStorageFile, IStorageFormatOption, TStorageSource } from 'vuesp-components/storage';

export interface IStorageLoadHandlers {
  onFile: (file: IStorageFile) => void;
}

export interface IStorageBrowserApi {
  files: Ref<IStorageFile[]>;
  path: Ref<string[]>;
  refresh: () => Promise<void>;
  reset: () => void;
}

// Adapters stay in the app: they own HTTP, device state and card mounting.
export interface IStorageAdapter {
  source: TStorageSource;
  root: string;
  title: ComputedRef<string>;
  emptyText: ComputedRef<string>;
  formatConfirm: string;
  formatOptions?: ComputedRef<IStorageFormatOption[]>;
  canUse: ComputedRef<boolean>;
  canFormat: ComputedRef<boolean>;
  used: ComputedRef<number>;
  total: ComputedRef<number>;
  disabledMessage?: ComputedRef<string | null>;

  load(path: string[], handlers: IStorageLoadHandlers): Promise<void>;
  upload(path: string[], files: FileList): Promise<IStorageFile[] | null>;
  createFolder(path: string[], name: string): Promise<boolean>;
  move(from: string, to: string): Promise<boolean>;
  remove(path: string[], file: IStorageFile): Promise<boolean>;
  format(fatType?: 16 | 32): Promise<boolean>;
  download(path: string[], file: IStorageFile): void;
  confirmRemove(path: string[], file: IStorageFile): string | null;
  filePath(path: string[], file: IStorageFile): string;
  dirPath(path: string[]): string;

  init?(api: IStorageBrowserApi): void;
}
