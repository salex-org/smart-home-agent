import {Pipe, PipeTransform} from "@angular/core";
import {MemoryEntry} from "../settings/settings.service";

@Pipe({standalone: true, name: 'memSize'})
export class MemSizePipe implements PipeTransform {
    transform(bytes: number | undefined): string {
        if (bytes == undefined) return "";
        if (isNaN(bytes) || bytes === 0) return '0 Bytes';

        const sizes = ['Bytes', 'KB', 'MB', 'GB', 'TB'];
        const i = Math.floor(Math.log(bytes) / Math.log(1024));
        return `${parseFloat((bytes / Math.pow(1024, i)).toFixed(2))} ${sizes[i]}`;
    }
}

@Pipe({standalone: true, name: 'rssi'})
export class RSSIPipe implements PipeTransform {
    transform(rssi: number | undefined): number {
        if (rssi == undefined) {
            return 0;
        }
        return (rssi + 100) / 50;
    }
}

@Pipe({standalone: true, name: 'memUsage'})
export class MemUsagePipe implements PipeTransform {
    transform(memEntry: MemoryEntry | undefined): number {
        if (memEntry == undefined) {
            return 0;
        }
        if(memEntry.used && memEntry.total) {
            return memEntry.used / memEntry.total;
        }
        return 0;
    }
}