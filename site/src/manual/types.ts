export interface Topic {
  /** URL-safe id, used in the address bar as #group/topic. */
  id: string;
  title: string;
  /** One sentence shown under the title. */
  lead: string;
  body: string;
}

export interface Group {
  id: string;
  title: string;
  topics: Topic[];
}
