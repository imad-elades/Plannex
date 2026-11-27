const RAW_BASE = (import.meta.env.VITE_API_BASE_URL || "").trim().replace(/\/+$/, "");

export const API_BASE = RAW_BASE;

export function apiUrl(path: string): string {
  if (/^https?:\/\//i.test(path)) return path;
  const p = path.startsWith("/") ? path : `/${path}`;
  return RAW_BASE ? `${RAW_BASE}${p}` : p;
}

export const api = {
  async get<T = any>(url: string): Promise<T> {
    const r = await fetch(apiUrl(url));
    if (!r.ok) {
      const txt = await r.text();
      throw new Error(txt || `HTTP ${r.status}`);
    }
    return r.json();
  },
  async post<T = any>(url: string, body?: any): Promise<T> {
    const r = await fetch(apiUrl(url), {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: body !== undefined ? JSON.stringify(body) : undefined,
    });
    if (!r.ok) {
      let msg = `HTTP ${r.status}`;
      try {
        const j = await r.json();
        msg = j.detail || j.message || msg;
      } catch {}
      throw new Error(msg);
    }
    return r.json();
  },
  async put<T = any>(url: string, body: any): Promise<T> {
    const r = await fetch(apiUrl(url), {
      method: "PUT",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
    });
    if (!r.ok) {
      let msg = `HTTP ${r.status}`;
      try {
        const j = await r.json();
        msg = j.detail || j.message || msg;
      } catch {}
      throw new Error(msg);
    }
    return r.json();
  },
  async del(url: string): Promise<Response> {
    return fetch(apiUrl(url), { method: "DELETE" });
  },
  async upload(url: string, formData: FormData): Promise<Response> {
    return fetch(apiUrl(url), { method: "POST", body: formData });
  },
};
