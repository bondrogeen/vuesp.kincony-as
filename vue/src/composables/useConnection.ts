import { onMounted, onUnmounted } from 'vue';
import { event } from '@/assets/js/';
import Queue from '@/assets/js/queue';

import { useStore } from '@/composables/useStore';
import { useWebSocketStore } from '@/stores/WebSocketStore';

import type { TMessage, TSend } from '@/types';
import type { TKey } from '@/generated/protocol';

export const useConnection = (init?: (send: TSend) => void, messages?: (message: TMessage) => void) => {
  const store = useStore();
  const webSocketStore = useWebSocketStore();

  // Queue is a rate limiter (one frame per 100 ms), not an outbound buffer:
  // wsSend drops frames while the socket is not OPEN, so a late send is lost.
  const queue = new Queue<{ key: TKey | number; object?: object }>(100, ({ key, object }) => {
    store.wsSend(key, object);
  });

  const onSend = (key: TKey | number, object?: object) => {
    queue.add({ key, object });
  };

  const onInit = () => {
    if (!store.isInit.value && init) init(onSend);
  };

  const unsubscribe = messages ? webSocketStore.subscribe(messages) : null;

  event.on('init', onInit);

  onMounted(() => {
    if (store.isInit.value && init) init(onSend);
  });

  onUnmounted(() => {
    event.off('init', onInit);
    unsubscribe?.();
  });

  return { ...store, onSend };
};
