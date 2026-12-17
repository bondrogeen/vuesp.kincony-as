import type { IStorageFile, IStorageFormatOption } from 'vuesp-components/storage';
import type { IStorageAdapter, IStorageBrowserApi, IStorageLoadHandlers } from '@/types/storage';

import { computed, ref } from 'vue';
import { useFetch } from '@vueuse/core';
import { createDownloadLink } from 'vuesp-components/helpers';

import { useLocale } from '@/composables/useLocale';
import { API } from '@/utils/const';

import { dirPath, filePath } from './paths';
import { buildUpload } from './upload';

interface ISdInfo {
  state?: boolean;
  ready?: boolean;
  mounted?: boolean;
  format?: boolean;
  total?: number;
  used?: number;
}

// The SD card state comes from /sd/info instead of the Device struct, so the
// shared protocol does not grow an optional field set for every project.
export const createSdAdapter = (): IStorageAdapter => {
  const { $t } = useLocale();

  const ready = ref(false);
  const total = ref(0);
  const used = ref(0);
  const formatSupported = ref(false);

  const canUse = computed(() => ready.value);
  const canFormat = computed(() => ready.value && formatSupported.value && total.value > 0);
  const disabledMessage = computed(() => $t('sd.removed'));

  const info = async () => {
    const { data } = await useFetch(`${API}/sd/info`, { cache: 'no-store' }).get().json();
    const value = data.value as ISdInfo | null;
    ready.value = Boolean(value?.state && value.ready);
    total.value = value?.total ?? 0;
    used.value = value?.used ?? 0;
    formatSupported.value = Boolean(value?.format);
    return ready.value;
  };

  const guard = async (): Promise<boolean> => {
    if (!(await info())) {
      return false;
    }
    return true;
  };

  const load = async (path: string[], handlers: IStorageLoadHandlers): Promise<void> => {
    await info();
    if (!ready.value) return;

    const { data } = await useFetch(`${API}/sd/list?path=${encodeURIComponent(dirPath(path))}`, {
      cache: 'no-store',
    })
      .get()
      .json();
    if (!Array.isArray(data.value)) return;

    for (const item of data.value as IStorageFile[]) {
      handlers.onFile({
        name: item.name,
        size: item.size,
        isDir: Boolean(item.isDir),
        isFile: Boolean(item.isFile),
      });
    }
  };

  const upload = async (path: string[], list: FileList): Promise<IStorageFile[] | null> => {
    if (!(await guard())) return null;

    const { body, files } = buildUpload(path, list);
    const { data } = await useFetch(`${API}/sd`, { body }).post().json();
    if (!data.value?.state) return null;

    await info();
    return files;
  };

  const createFolder = async (path: string[], name: string): Promise<boolean> => {
    if (!(await guard())) return false;

    const full = `${dirPath(path)}${name}`;
    const { data } = await useFetch(`${API}/sd/mkdir?path=${encodeURIComponent(full)}`).post().json();
    if (!data.value?.state) return false;

    await info();
    return true;
  };

  const move = async (from: string, to: string): Promise<boolean> => {
    if (!(await guard())) return false;

    const { data } = await useFetch(
      `${API}/sd/rename?from=${encodeURIComponent(from)}&to=${encodeURIComponent(to)}`,
    )
      .post()
      .json();
    if (!data.value?.state) return false;

    await info();
    return true;
  };

  const remove = async (path: string[], file: IStorageFile): Promise<boolean> => {
    if (!(await guard())) return false;

    const suffix = file.isDir ? '&recursive=1' : '';
    const { data } = await useFetch(`${API}/sd?file=${encodeURIComponent(filePath(path, file))}${suffix}`)
      .delete()
      .json();
    if (!data.value?.state) return false;

    await info();
    return true;
  };

  const format = async (fatType: 16 | 32 = 16): Promise<boolean> => {
    if (!(await guard())) return false;

    const { data } = await useFetch(`${API}/sd/format?fat=${fatType}`).post().json();
    await info();
    return Boolean(data.value?.state);
  };

  const formatOptions = computed<IStorageFormatOption[]>(() => {
    const fat32 = total.value >= 0x400000 * 512;
    return [
      {
        fat: 16,
        label: $t('storage.formatFat16'),
        available: !fat32,
        reason: fat32 ? $t('storage.formatFat16Unavailable') : undefined,
      },
      {
        fat: 32,
        label: $t('storage.formatFat32'),
        available: fat32,
        reason: fat32 ? undefined : $t('storage.formatFat32Unavailable'),
      },
    ];
  });

  const download = (path: string[], file: IStorageFile) => {
    createDownloadLink(`${API}/sd?file=${encodeURIComponent(filePath(path, file))}`, file.name);
  };

  return {
    source: 'sd',
    root: 'SD',
    title: computed(() => $t('sd.title')),
    emptyText: computed(() => $t('storage.empty')),
    formatConfirm: 'sd.format',
    formatOptions,
    canUse,
    canFormat,
    used: computed(() => used.value),
    total: computed(() => total.value),
    disabledMessage,
    dirPath,
    filePath,
    load,
    upload,
    createFolder,
    move,
    remove,
    format,
    download,
    confirmRemove: (_path, file) => (file.isDir ? 'storage.deleteDir' : 'sd.delete'),
    init(api: IStorageBrowserApi) {
      const attempt = async (count: number) => {
        await api.refresh();
        if (!ready.value && count < 4) {
          window.setTimeout(() => void attempt(count + 1), 1000);
        }
      };
      void attempt(0);
    },
  };
};
