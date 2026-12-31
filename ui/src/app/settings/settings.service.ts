import {Injectable, Pipe, PipeTransform} from "@angular/core";
import {HttpClient} from "@angular/common/http";
import {distinct, flatMap, mergeMap, Observable, of} from "rxjs";

export class WiFi {
    public ssid? : string;
    public rssi? : number;
    public channel? : string;
    public encrypted? : boolean;
}

export class Client {
    public enabled?: boolean;
    public ssid?: string;
    public ip?: string;
    public gateway?: string;
    public subnet?: string;
    public dns?: string;
    public connected?: boolean;
    public rssi?: number;
}

export class AccessPoint {
    public ip?: string;
    public subnet?: string;
}

export class Network {
    public client?: Client;
    public ap?: AccessPoint;
}

export class Settings {
    public name? : string;
    public editable? : boolean;
    public wifi?: Network;
}

export class Memory {
    public heap?: MemoryEntry;
    public config?: MemoryEntry;
}

export class MemoryEntry {
    public total?: number;
    public used?: number;
}

export class Chip {
    public model?: string;
    public revision?: number;
    public cores?: number;
}

export class Libraries {
    public json?: string;
    public websocket?: string;
}

export class Software {
    public esp?: string
    public arduino?: string
    public libraries?: Libraries;
}

export class Hardware {
    public chip?: Chip;
    public memory?: Memory;
}

export class Info {
    public hardware?: Hardware;
    public software?: Software;
}

export class ControllerSettings {
    public name?: string;
    public password?: string;

    containsData(): boolean {
        if(this.name && this.name.trim().length > 0) {
            return true;
        }
        if(this.password && this.password.trim().length > 0) {
            return true;
        }
        return false;
    }
}

export class WiFiSettings {
    public ssid? : string;
    public password? : string;
    public enabled? : boolean;
}

@Injectable({
    providedIn: 'root'
})
export class SettingsService {
    constructor(private http: HttpClient) {
    }

    scanNetworks(): Observable<WiFi[]> {
        return this.http.get<WiFi[]>("/api/wifi");
    }

    reed(): Observable<Settings> {
        return this.http.get<Settings>("/api/settings");
    }

    reedInfo(): Observable<Info> {
        return this.http.get<Info>("/api/info");
    }

    updateDeviceSettings(settings: ControllerSettings): Observable<Object> {
        return this.http.patch("/api/settings/controller", settings);
    }

    updateWiFiSettings(settings: WiFiSettings): Observable<Object> {
        return this.http.patch("/api/settings/wifi", settings);
    }

}