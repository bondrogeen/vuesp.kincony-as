import type { IFiles, TMessage } from '@/types';
import type { IStorageFile } from 'vuesp-components/storage';
import type { IStorageAdapter, IStorageBrowserApi, IStorageLoadHandlers } from '@/types/storage';

import { computed, watch } from 'vue';
import { useFetch } from '@vueuse/core';
import { createDownloadLink } from 'vuesp-components/helpers';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import { CMD, KEY } from '@/generated/protocol';
import { PATH_FS } from '@/utils/const';

import { dirPath, filePath } from './paths';
import { buildUpload } from './upload';

interface IActiveLoad {
  onFile: (file: IStorageFile) => void;
  resolve: () => void;
  reset: () => void;
  timer: number;
}

export const createFsAdapter = (): IStorageAdapter => {
  const { $t } = useLocale();
  const { main, isInit, onDialog, onSend } = useConnection(undefined, (message: TMessage) => {
    if (message.key !== KEY.FILES || !message.object || !active) return;
    const item = message.object as IFiles;
    active.onFile({
      name: item.name,
      size: item.size,
      isDir: Boolean(item.isDir),
      isFile: Boolean(item.isFile),
    });
    active.reset();
  });

  const used = computed(() => main.value.info.usedBytes ?? 0);
  const total = computed(() => main.value.info.totalBytes ?? 0);

  let active: IActiveLoad | null = null;
  let sequence = 0;

  const load = (path: string[], handlers: IStorageLoadHandlers): Promise<void> =>
    new Promise<void>((resolve) => {
      const token = ++sequence;
      if (active) {
        clearTimeout(active.timer);
        const previous = active;
        active = null;
        previous.resolve();
      }

      let current: IActiveLoad;
      const finish = () => {
        if (active !== current) return;
        clearTimeout(current.timer);
        active = null;
        resolve();
      };
      const reset = () => {
        clearTimeout(current.timer);
        current.timer = window.setTimeout(finish, 1500);
      };

      current = {
        onFile: (file) => {
          if (token === sequence) handlers.onFile(file);
        },
        resolve,
        reset,
        timer: 0,
      };
      active = current;
      reset();
      onSend(KEY.FILES, { command: CMD.GET, name: dirPath(path) });
    });

  const upload = async (path: string[], list: FileList): Promise<IStorageFile[] | null> => {
    const info = main.value.info;
    const { body, files, total: size } = buildUpload(path, list);

    if (info && info.totalBytes > 0 && size >= info.totalBytes - info.usedBytes) {
      onDialog({ value: true, message: $t('storage.noSpace') });
      return null;
    }

    const { data } = await useFetch(PATH_FS, { body }).post().json();
    if (!data.value?.state) {
      onDialog({ value: true, message: $t('storage.uploadError') });
      return null;
    }

    onSend(KEY.INFO);
    return files;
  };

  const createFolder = async (path: string[], name: string): Promise<boolean> => {
    const full = `${dirPath(path)}${name}`;
    const { data } = await useFetch(`${PATH_FS}?mkdir=${encodeURIComponent(full)}`).post().json();
    if (!data.value?.state) {
      onDialog({ value: true, message: $t('storage.createError') });
      return false;
    }
    onSend(KEY.INFO);
    return true;
  };

  const move = async (from: string, to: string): Promise<boolean> => {
    const { data } = await useFetch(
      `${PATH_FS}?rename=${encodeURIComponent(from)}&to=${encodeURIComponent(to)}`,
    )
      .post()
      .json();
    if (!data.value?.state) return false;
    onSend(KEY.INFO);
    return true;
  };

  const remove = async (path: string[], file: IStorageFile): Promise<boolean> => {
    const suffix = file.isDir ? '&recursive=1' : '';
    const { data } = await useFetch(`${PATH_FS}?file=${encodeURIComponent(filePath(path, file))}${suffix}`)
      .delete()
      .json();
    if (!data.value?.state) {
      onDialog({ value: true, message: $t('storage.deleteError') });
      return false;
    }
    onSend(KEY.INFO);
    return true;
  };

  const format = async (): Promise<boolean> => {
    const { data } = await useFetch(`${PATH_FS}?format=true`).post().json();
    if (!data.value?.state) return false;
    onSend(KEY.INFO);
    return true;
  };

  const download = (path: string[], file: IStorageFile) => {
    createDownloadLink(`${PATH_FS}?file=${encodeURIComponent(filePath(path, file))}`, file.name);
  };

  return {
    source: 'fs',
    root: 'root',
    title: computed(() => $t('storage.title')),
    emptyText: computed(() => $t('storage.empty')),
    formatConfirm: 'dialog.allDel',
    canUse: computed(() => true),
    canFormat: computed(() => true),
    used,
    total,
    dirPath,
    filePath,
    load,
    upload,
    createFolder,
    move,
    remove,
    format,
    download,
    confirmRemove: (path, file) =>
      filePath(path, file).includes('www')
        ? 'dialog.wwwDir'
        : file.isDir
          ? 'storage.deleteDir'
          : null,
    init(api: IStorageBrowserApi) {
      onSend(KEY.INFO);
      watch(
        isInit,
        (ready) => {
          if (ready) void api.refresh();
        },
        { immediate: true },
      );
    },
  };
};
