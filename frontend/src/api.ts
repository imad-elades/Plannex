export const api = {
  async get<T = any>(url: string): Promise<T> {
    const r = await fetch(url);
    if (!r.ok) {
      const txt = await r.text();
      throw new Error(txt || `HTTP ${r.status}`);
    }
    return r.json();
  },
  async post<T = any>(url: string, body?: any): Promise<T> {
    const r = await fetch(url, {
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
    const r = await fetch(url, {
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
};
