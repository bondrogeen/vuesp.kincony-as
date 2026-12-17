import type { IStorageFile } from 'vuesp-components/storage';

type TFileRef = Pick<IStorageFile, 'name'>;

// The browser path starts with the adapter root, the rest are real segments.
export const dirPath = (path: string[]): string => {
  const sub = path.slice(1).join('/');
  return sub ? `/${sub}/` : '/';
};

export const filePath = (path: string[], file: TFileRef): string => `${dirPath(path)}${file.name}`;
