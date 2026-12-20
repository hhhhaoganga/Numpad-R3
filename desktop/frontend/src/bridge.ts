import { codes } from '../../../shared/generated/protocol';
export const bridge = (window as any).chrome?.webview;
export const post = (message: string) => bridge?.postMessage(message);
export const pop = (mask: number) => codes.reduce((count, _, i) => count + ((mask >> i) & 1), 0);
export let model: any;
export function attachModel(value: any) {
  model = value;
}
