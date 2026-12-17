import type { IStorageFile } from 'vuesp-components/storage';

import { filePath } from './paths';

export interface IUploadBatch {
  body: FormData;
  files: IStorageFile[];
  total: number;
}

// Both adapters build the same multipart body: keep the field names and the
// uploaded file list in one place.
export const buildUpload = (path: string[], list: FileList): IUploadBatch => {
  const body = new FormData();
  const files: IStorageFile[] = [];
  let total = 0;

  for (let i = 0; i < list.length; i++) {
    const file = list.item(i);
    if (!file) continue;
    total += file.size;
    files.push({ name: file.name, size: file.size, isDir: false, isFile: true });
    body.append(`file[${i}]`, file, filePath(path, file));
  }

  return { body, files, total };
};
