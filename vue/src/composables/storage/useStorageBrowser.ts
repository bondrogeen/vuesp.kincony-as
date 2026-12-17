import type { IListItem } from '@/types';
import type { IStorageBrowser, IStorageFile, TStorageAction } from 'vuesp-components/storage';
import type { IStorageAdapter } from '@/types/storage';

import { computed, ref } from 'vue';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import {
  copyStorage,
  onStorageReload,
  reloadStorages,
  STORAGE_DRAG_MIME,
  type IStorageDrag,
} from '@/composables/storage/useStorageTransfer';

export const useStorageBrowser = (adapter: IStorageAdapter): IStorageBrowser => {
  const { $t } = useLocale();
  const { onDialog } = useConnection();

  const path = ref<string[]>([adapter.root]);
  const files = ref<IStorageFile[]>([]);
  const loading = ref(false);

  let sequence = 0;

  const reset = () => {
    sequence++;
    path.value = [adapter.root];
    files.value = [];
    loading.value = false;
  };

  const load = async () => {
    const token = ++sequence;
    files.value = [];
    loading.value = true;
    try {
      await adapter.load(path.value, {
        onFile: (file) => {
          if (token === sequence) files.value.push(file);
        },
      });
    } finally {
      if (token === sequence) loading.value = false;
    }
  };

  const navigate = (index: number) => {
    if (path.value.length <= index + 1) return;
    path.value = path.value.slice(0, index + 1);
    void load();
  };

  const open = (file: IStorageFile) => {
    if (!file.isDir) return;
    path.value.push(file.name);
    void load();
  };

  const doFormat = async (fatType?: 16 | 32) => {
    const ok = await adapter.format(fatType);
    if (!ok) {
      onDialog({ value: true, message: $t('storage.formatError') });
      return;
    }
    reset();
    await load();
  };

  const action = (value: TStorageAction) => {
    if (value === 'reload') {
      void load();
      return;
    }
    if (value === 'format') {
      onDialog({ value: true, message: $t(adapter.formatConfirm), callback: () => void doFormat() });
      return;
    }
    if (value === 'format16' || value === 'format32') {
      const fatType = value === 'format32' ? 32 : 16;
      const option = adapter.formatOptions?.value.find((item) => item.fat === fatType);
      if (option && !option.available) {
        if (option.reason) onDialog({ value: true, message: option.reason });
        return;
      }
      onDialog({
        value: true,
        message: $t(adapter.formatConfirm, { fat: fatType }),
        callback: () => void doFormat(fatType),
      });
    }
  };

  const doRemove = async (file: IStorageFile) => {
    const ok = await adapter.remove(path.value, file);
    if (ok) files.value = files.value.filter((item) => item.name !== file.name);
  };

  const fileAction = (file: IStorageFile, value: TStorageAction) => {
    if (value === 'download') {
      adapter.download(path.value, file);
      return;
    }
    if (value === 'remove') {
      const confirm = adapter.confirmRemove(path.value, file);
      if (confirm) {
        onDialog({ value: true, message: $t(confirm, { name: file.name }), callback: () => void doRemove(file) });
      } else {
        void doRemove(file);
      }
    }
  };

  const upload = async (list: FileList) => {
    if (!adapter.canUse.value) {
      const message = adapter.disabledMessage?.value;
      if (message) onDialog({ value: true, message });
      return;
    }

    const uploaded = await adapter.upload(path.value, list);
    if (!uploaded?.length) return;

    const names = new Set(uploaded.map((file) => file.name));
    files.value = [...files.value.filter((file) => !names.has(file.name)), ...uploaded];
  };

  const createFolder = async (name: string): Promise<boolean> => {
    if (!adapter.canUse.value) {
      const message = adapter.disabledMessage?.value;
      if (message) onDialog({ value: true, message });
      return false;
    }

    const duplicate = files.value.some((file) => file.name.toLowerCase() === name.toLowerCase());
    if (duplicate) {
      onDialog({ value: true, message: $t('storage.exists') });
      return false;
    }

    const ok = await adapter.createFolder(path.value, name);
    if (!ok) return false;
    files.value = [...files.value, { name, size: 0, isDir: true, isFile: false }];
    return true;
  };

  const dragStart = (event: DragEvent, file: IStorageFile) => {
    const drag: IStorageDrag = {
      source: adapter.source,
      path: adapter.filePath(path.value, file),
      name: file.name,
      isDir: file.isDir,
    };
    event.dataTransfer?.setData(STORAGE_DRAG_MIME, JSON.stringify(drag));
    if (event.dataTransfer) event.dataTransfer.effectAllowed = 'copy';
  };

  const drop = async (event: DragEvent, target?: IStorageFile) => {
    if (!adapter.canUse.value) {
      const message = adapter.disabledMessage?.value;
      if (message) onDialog({ value: true, message });
      return;
    }

    const raw = event.dataTransfer?.getData(STORAGE_DRAG_MIME);
    if (!raw) return;

    let drag: IStorageDrag;
    try {
      drag = JSON.parse(raw) as IStorageDrag;
    } catch {
      return;
    }

    if (drag.source === adapter.source) {
      if (!target?.isDir) return;

      const from = drag.path;
      const folder = adapter.filePath(path.value, target);
      const to = `${folder}/${drag.name}`;
      if (from === to) return;
      if (drag.isDir && (to === from || to.startsWith(`${from}/`))) return;

      const moved = await adapter.move(from, to);
      if (!moved) {
        onDialog({ value: true, message: $t('storage.moveError') });
        return;
      }
      files.value = files.value.filter((item) => item.name !== drag.name);
      return;
    }

    const dir = target?.isDir ? adapter.filePath(path.value, target) : adapter.dirPath(path.value);
    const ok = await copyStorage(drag, { source: adapter.source, dir });
    if (ok) {
      reloadStorages();
    } else {
      onDialog({ value: true, message: $t('storage.copyError') });
    }
  };

  const mainMenu = computed<IListItem<TStorageAction>[]>(() => {
    const items: IListItem<TStorageAction>[] = [];
    if (adapter.canUse.value) {
      items.push({ name: $t('storage.createFolder'), value: 'mkdir' });
      items.push({ name: $t('upload'), value: 'upload' });
    }
    items.push({ name: $t('reload'), value: 'reload' });
    if (adapter.canFormat.value) {
      if (adapter.formatOptions) {
        for (const option of adapter.formatOptions.value) {
          items.push({
            name: option.label,
            value: option.fat === 32 ? 'format32' : 'format16',
          });
        }
      } else {
        items.push({ name: $t('format'), value: 'format' });
      }
    }
    return items;
  });

  const fileMenu = (file: IStorageFile): IListItem<TStorageAction>[] => [
    ...(file.isDir ? [] : [{ name: $t('download'), value: 'download' as TStorageAction }]),
    { name: $t('remove'), value: 'remove' },
  ];

  onStorageReload(() => void load());
  adapter.init?.({ files, path, refresh: load, reset });

  return {
    source: adapter.source,
    title: adapter.title,
    path,
    files,
    loading,
    emptyText: adapter.emptyText,
    used: adapter.used,
    total: adapter.total,
    mainMenu,
    fileMenu,
    refresh: load,
    navigate,
    open,
    action,
    fileAction,
    upload,
    createFolder,
    dragStart,
    drop,
  };
};
